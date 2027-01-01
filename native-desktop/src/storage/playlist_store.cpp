#include "playlist_store.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <stdexcept>
#ifdef LX_WITH_ZLIB
#include <zlib.h>
#endif

namespace lx::storage {
namespace fs = std::filesystem;
namespace {
class Transaction {
 public:
  explicit Transaction(SqliteCompat& db) : db_(db) { db_.execute("BEGIN IMMEDIATE"); }
  void commit() { db_.execute("COMMIT"); committed_ = true; }
  ~Transaction() {
    if (!committed_) {
      try { db_.execute("ROLLBACK"); } catch (...) {}
    }
  }
 private:
  SqliteCompat& db_;
  bool committed_ = false;
};

std::string scalar(SqliteCompat& db, const char* sql, const SqliteCompat::Values& params = {}) {
  std::string result;
  db.execute(sql, params, [&](const auto& row) { result = row.at(0); });
  return result;
}

std::string trimmed(const std::string& name) {
  const auto first = name.find_first_not_of(" \t\n\r");
  if (first == std::string::npos) throw std::runtime_error("请输入歌单名称");
  return name.substr(first, name.find_last_not_of(" \t\n\r") - first + 1);
}

std::string extension(const fs::path& path) {
  auto s = utf8Path(path.extension());
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

std::string readBackup(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) throw std::runtime_error("无法读取歌单文件");
  constexpr std::size_t limit = 64 * 1024 * 1024;
  std::array<char, 32768> input{};
  std::string json;
  if (file.peek() == 0x1f) {
#ifdef LX_WITH_ZLIB
    std::array<char, 32768> output{};
    z_stream z{};
    if (inflateInit2(&z, 16 + MAX_WBITS) != Z_OK) throw std::runtime_error("无法初始化解压器");
    struct End { z_stream& z; ~End() { inflateEnd(&z); } } end{z};
    int rc = Z_OK;
    while (rc == Z_OK) {
      if (!z.avail_in) {
        file.read(input.data(), input.size());
        z.next_in = reinterpret_cast<Bytef*>(input.data());
        z.avail_in = static_cast<uInt>(file.gcount());
      }
      z.next_out = reinterpret_cast<Bytef*>(output.data());
      z.avail_out = static_cast<uInt>(output.size());
      rc = inflate(&z, Z_NO_FLUSH);
      json.append(output.data(), output.size() - z.avail_out);
      if (json.size() > limit) throw std::runtime_error("歌单解压后超过 64 MiB");
    }
    if (rc != Z_STREAM_END) throw std::runtime_error("压缩歌单损坏或不完整");
#else
    throw std::runtime_error("当前构建未启用 zlib，请导入 JSON 或 SQLite 歌单");
#endif
  } else {
    while (file.read(input.data(), input.size()) || file.gcount()) {
      json.append(input.data(), file.gcount());
      if (json.size() > limit) throw std::runtime_error("歌单超过 64 MiB");
    }
    if (json.starts_with("\xef\xbb\xbf")) json.erase(0, 3);
  }
  return json;
}
}

std::string utf8Path(const fs::path& path) {
  const auto bytes = path.u8string();
  return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}
bool isAudioFile(const fs::path& path) {
  const auto ext = extension(path);
  return ext == ".wav" || ext == ".mp3" || ext == ".flac" || ext == ".m4a" ||
         ext == ".aac" || ext == ".ogg";
}

PlaylistStore::PlaylistStore(const fs::path& library, bool seed) {
  if (library.has_parent_path()) fs::create_directories(library.parent_path());
  if (!db_.openLibrary(library)) throw std::runtime_error("无法打开本地歌单库");
  db_.execute("PRAGMA foreign_keys=ON");
  db_.execute("PRAGMA busy_timeout=3000");
  Transaction tx(db_);
  db_.execute("CREATE TABLE IF NOT EXISTS lx_lists("
              "id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE COLLATE NOCASE)");
  db_.execute("CREATE TABLE IF NOT EXISTS lx_tracks("
              "id INTEGER PRIMARY KEY AUTOINCREMENT, list_id INTEGER NOT NULL REFERENCES lx_lists(id) ON DELETE CASCADE,"
              "position INTEGER NOT NULL, title TEXT, artist TEXT, album TEXT, duration TEXT, file_path TEXT, song_id TEXT)");
  db_.execute("CREATE INDEX IF NOT EXISTS lx_position ON lx_tracks(list_id,position)");
  db_.execute("CREATE INDEX IF NOT EXISTS lx_path ON lx_tracks(list_id,file_path COLLATE NOCASE)");
  db_.execute("CREATE TABLE IF NOT EXISTS lx_selection("
              "slot INTEGER PRIMARY KEY, list_id INTEGER REFERENCES lx_lists(id) ON DELETE CASCADE)");
  db_.execute("CREATE TABLE IF NOT EXISTS lx_downloads("
              "id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT,artist TEXT,album TEXT,duration TEXT,"
              "file_path TEXT NOT NULL UNIQUE)");
  db_.execute("CREATE TABLE IF NOT EXISTS lx_options(key TEXT PRIMARY KEY, value TEXT NOT NULL)");
  // Older native libraries have neither a source column nor the raw LX backup fields.
  if (scalar(db_, "SELECT 1 FROM pragma_table_info('lx_lists') WHERE name='backup'").empty())
    db_.execute("ALTER TABLE lx_lists ADD COLUMN backup TEXT NOT NULL DEFAULT '{}'");
  if (scalar(db_, "SELECT 1 FROM pragma_table_info('lx_tracks') WHERE name='backup'").empty())
    db_.execute("ALTER TABLE lx_tracks ADD COLUMN backup TEXT NOT NULL DEFAULT '{}'");
  if (scalar(db_, "SELECT 1 FROM pragma_table_info('lx_tracks') WHERE name='source'").empty()) {
    db_.execute("ALTER TABLE lx_tracks ADD COLUMN source TEXT NOT NULL DEFAULT 'local'");
    db_.execute("UPDATE lx_tracks SET source='' WHERE coalesce(file_path,'')=''");
  }
  db_.execute("UPDATE lx_lists SET backup=json_object('id','userlist_'||lower(hex(randomblob(12)))) "
              "WHERE backup='{}'");
  if (seed && active().empty()) insert("本地音乐", false);
  tx.commit();
}

std::vector<Playlist> PlaylistStore::lists() {
  std::vector<Playlist> result;
  db_.execute("SELECT id,name FROM lx_lists ORDER BY id", {}, [&](const auto& r) {
    result.push_back({r[0], r[1]});
  });
  return result;
}
std::vector<Track> PlaylistStore::tracks(const std::string& list) {
  std::vector<Track> result;
  db_.execute("SELECT id,title,artist,album,duration,file_path,song_id,source FROM lx_tracks "
              "WHERE list_id=? ORDER BY position,id", {list}, [&](const auto& r) {
    result.push_back({r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]});
  });
  return result;
}
void PlaylistStore::recordDownload(const Track& song,const std::filesystem::path& file) {
  db_.execute("INSERT OR REPLACE INTO lx_downloads(title,artist,album,duration,file_path) VALUES(?,?,?,?,?)",
              {song.title,song.artist,song.album,song.duration,utf8Path(file)});
}
std::vector<Track> PlaylistStore::downloads() {
  std::vector<Track> history;
  db_.execute("SELECT id,title,artist,album,duration,file_path FROM lx_downloads ORDER BY id DESC",{},
    [&](const auto& r){history.push_back({"dl:"+r[0],r[1],r[2],r[3],r[4],r[5],"","local"});});
  return history;
}
std::vector<Track> PlaylistStore::lastOnline() {
  std::vector<Track> result;
  db_.execute(R"sql(
    SELECT json_extract(value,'$.id'),json_extract(value,'$.name'),json_extract(value,'$.singer'),
           json_extract(value,'$.meta.albumName'),json_extract(value,'$.interval'),json_extract(value,'$.source'),value
    FROM lx_options WHERE key='player.lastOnline' AND json_valid(value)
  )sql",{},[&](const auto& row) {
    if (!row[0].empty() && !row[5].empty() && row[5]!="local")
      result.push_back({"search:"+row[0],row[1],row[2],row[3],row[4],"",row[0],row[5],row[6]});
  });
  return result;
}
void PlaylistStore::forgetDownload(const std::string& id) {
  if (id.starts_with("dl:")) db_.execute("DELETE FROM lx_downloads WHERE id=?",{id.substr(3)});
}
std::string PlaylistStore::active() {
  return scalar(db_, "SELECT coalesce((SELECT list_id FROM lx_selection WHERE slot=1),"
                     "(SELECT min(id) FROM lx_lists))");
}
void PlaylistStore::select(const std::string& id) {
  db_.execute("INSERT OR REPLACE INTO lx_selection(slot,list_id) VALUES(1,?)", {id});
}
std::string PlaylistStore::insert(const std::string& name, bool allowSuffix) {
  auto base = trimmed(name), candidate = base;
  for (int n = 2; !scalar(db_, "SELECT id FROM lx_lists WHERE name=?", {candidate}).empty(); ++n) {
    if (!allowSuffix) throw std::runtime_error("歌单名称已存在");
    candidate = base + " (" + std::to_string(n) + ")";
  }
  return scalar(db_, "INSERT INTO lx_lists(name,backup) VALUES(?,"
                     "json_object('id','userlist_'||lower(hex(randomblob(12))))) RETURNING id", {candidate});
}
std::string PlaylistStore::create(const std::string& name) {
  Transaction tx(db_);
  auto id = insert(name, false);
  select(id);
  tx.commit();
  return id;
}
void PlaylistStore::rename(const std::string& id, const std::string& name) {
  auto value = trimmed(name);
  if (!scalar(db_, "SELECT id FROM lx_lists WHERE name=? AND id<>?", {value,id}).empty())
    throw std::runtime_error("歌单名称已存在");
  db_.execute("UPDATE lx_lists SET name=? WHERE id=?", {value,id});
}
void PlaylistStore::erase(const std::string& id) {
  Transaction tx(db_);
  db_.execute("DELETE FROM lx_lists WHERE id=?", {id});
  if (active().empty()) insert("本地音乐", false);
  tx.commit();
}
std::size_t PlaylistStore::addFiles(const std::string& list, const std::vector<fs::path>& paths) {
  Transaction tx(db_);
  std::size_t added = 0;
  for (const auto& path : paths) {
    std::error_code ec;
    if (!isAudioFile(path) || !fs::is_regular_file(path, ec)) continue;
    auto file = fs::absolute(path).lexically_normal();
    if (!scalar(db_,"SELECT 1 FROM lx_tracks WHERE list_id=? AND file_path=? COLLATE NOCASE",
                {list,utf8Path(file)}).empty()) continue;
    Track tags;
#ifdef _WIN32
    tags=readFileTags(file);
#endif
    db_.execute("INSERT INTO lx_tracks(list_id,position,title,file_path,artist,album,duration) "
                "VALUES(?1,coalesce((SELECT max(position)+1 FROM lx_tracks WHERE list_id=?1),0),?2,?3,?4,?5,?6)",
                {list,tags.title.empty() ? utf8Path(file.stem()) : tags.title,utf8Path(file),
                 tags.artist,tags.album,tags.duration});
    ++added;
  }
  tx.commit();
  return added;
}
void PlaylistStore::fillLocalTags(const std::string& list) {
#ifdef _WIN32
  Transaction tx(db_);
  for (const auto& t:tracks(list)) {
    if (t.source!="local" || t.filePath.empty() ||
        (!t.duration.empty() && !t.album.empty() && !t.artist.empty())) continue;
    fs::path path(reinterpret_cast<const char8_t*>(t.filePath.c_str()));
    std::error_code ec;
    if (!fs::is_regular_file(path,ec)) continue;
    auto tags=readFileTags(path);
    db_.execute("UPDATE lx_tracks SET artist=coalesce(nullif(artist,''),?),"
                "album=coalesce(nullif(album,''),?),duration=coalesce(nullif(duration,''),?) WHERE id=?",
                {tags.artist,tags.album,tags.duration,t.id});
  }
  tx.commit();
#else
  (void)list;
#endif
}
void PlaylistStore::removeTrack(const std::string& list, const std::string& track) {
  db_.execute("DELETE FROM lx_tracks WHERE list_id=? AND id=?", {list,track});
}
void PlaylistStore::removeTracks(const std::string& list, const std::vector<std::string>& ids) {
  Transaction tx(db_);
  for (const auto& id : ids) removeTrack(list,id);
  tx.commit();
}
void PlaylistStore::sort(const std::string& list, core::SortField field, core::SortDirection direction) {
  Transaction tx(db_);
  const auto items=tracks(list);
  const auto order=core::sortedOrder(items,field,direction);
  for (std::size_t i=0;i<order.size();++i)
    db_.execute("UPDATE lx_tracks SET position=? WHERE id=? AND list_id=?",
                {std::to_string(i),items[order[i]].id,list});
  tx.commit();
}
core::PlayMode PlaylistStore::playMode() {
  const auto key=scalar(db_,"SELECT value FROM lx_options WHERE key='play_mode'");
  for (std::size_t i=0;i<core::modeKeys.size();++i)
    if (core::modeKeys[i]==key) return static_cast<core::PlayMode>(i);
  return core::PlayMode::ListLoop;
}
void PlaylistStore::setPlayMode(core::PlayMode mode) {
  db_.execute("INSERT OR REPLACE INTO lx_options(key,value) VALUES('play_mode',?)",
              {core::modeKeys.at(static_cast<std::size_t>(mode))});
}
bool PlaylistStore::copyTrack(const std::string& track, const std::string& destination) {
  return !scalar(db_, R"sql(
    INSERT INTO lx_tracks(list_id,position,title,artist,album,duration,file_path,song_id,source,backup)
    SELECT ?2,coalesce((SELECT max(position)+1 FROM lx_tracks WHERE list_id=?2),0),
           title,artist,album,duration,file_path,song_id,source,backup
    FROM lx_tracks AS src WHERE src.id=?1 AND src.list_id<>?2 AND NOT EXISTS (
      SELECT 1 FROM lx_tracks AS dest WHERE dest.list_id=?2 AND
      ((src.file_path<>'' AND dest.file_path=src.file_path COLLATE NOCASE) OR
       (coalesce(src.file_path,'')='' AND src.song_id<>'' AND src.song_id=dest.song_id AND src.source=dest.source)))
    RETURNING id
  )sql", {track,destination}).empty();
}
std::string PlaylistStore::option(const std::string& key) {
  // The SQLite wrapper returns NUL-terminated text. Reject a truncated option before conversion.
  return scalar(db_,"SELECT value FROM lx_options WHERE key=? AND instr(value,char(0))=0",{key});
}
void PlaylistStore::setOption(const std::string& key,const std::string& value) {
  db_.execute("INSERT OR REPLACE INTO lx_options(key,value) VALUES(?,?)",{key,value});
}
std::vector<std::string> PlaylistStore::sourceNames() {
  std::vector<std::string> names;
  db_.execute("SELECT substr(key,15) FROM lx_options WHERE key GLOB 'online.script.*' ORDER BY key",
              {},[&](const auto& row){names.push_back(row[0]);});
  // Filenames on Windows cannot contain line breaks. Ignore stale names and
  // duplicates, and append previously unordered scripts in deterministic order.
  auto order=option("online.name")+"\n"+option("online.order")+"\n";
  auto next=names.begin();
  for (size_t start=0;start<order.size();) {
    auto end=order.find('\n',start);
    auto it=std::find(next,names.end(),order.substr(start,end-start));
    if (it!=names.end()) {
      std::rotate(next,it,it+1);
      ++next;
    }
    start=end+1;
  }
  return names;
}
void PlaylistStore::setSourceOrder(const std::vector<std::string>& names,bool enable) {
  Transaction tx(db_);
  auto stored=sourceNames();
  if (names.empty() || !std::is_permutation(names.begin(),names.end(),stored.begin(),stored.end()))
    throw std::runtime_error("音源列表已变更，请重新排序");
  std::string order;
  for (const auto& name:names) {
    if (!order.empty()) order+='\n';
    order+=name;
  }
  setOption("online.order",order);
  if (enable || !option("online.name").empty()) setOption("online.name",names.front());
  tx.commit();
}
void PlaylistStore::removeSource(const std::string& name) {
  Transaction tx(db_);
  db_.execute("DELETE FROM lx_options WHERE key=?",{"online.script."+name});
  if (option("online.name")==name) {
    auto remaining=sourceNames();
    setOption("online.name",remaining.empty()?"":remaining.front());
  }
  tx.commit();
}
std::string PlaylistStore::onlineMetadata(const std::string& track) {
  return scalar(db_,"SELECT backup FROM lx_tracks WHERE id=? AND source<>'local'",{track});
}
bool PlaylistStore::saveOnline(const std::string& list,const std::string& metadata) {
  if (scalar(db_,"SELECT 1 WHERE json_extract(?1,'$.id')<>'' AND json_extract(?1,'$.name')<>'' "
                 "AND json_extract(?1,'$.source') NOT IN ('','local') AND json_type(?1,'$.meta')='object'",
                 {metadata}).empty()) throw std::runtime_error("在线歌曲信息不完整");
  return !scalar(db_,R"sql(
    INSERT INTO lx_tracks(list_id,position,title,artist,album,duration,file_path,song_id,source,backup)
    SELECT ?1,coalesce((SELECT max(position)+1 FROM lx_tracks WHERE list_id=?1),0),
      json_extract(?2,'$.name'),json_extract(?2,'$.singer'),json_extract(?2,'$.meta.albumName'),
      json_extract(?2,'$.interval'),'',json_extract(?2,'$.id'),json_extract(?2,'$.source'),json(?2)
    WHERE NOT EXISTS(SELECT 1 FROM lx_tracks WHERE list_id=?1 AND song_id=json_extract(?2,'$.id')
                     AND source=json_extract(?2,'$.source'))
    RETURNING id
  )sql",{list,metadata}).empty();
}
void PlaylistStore::moveTrack(const std::string& list, const std::string& track, int direction) {
  Transaction tx(db_);
  auto pos = scalar(db_, "SELECT position FROM lx_tracks WHERE list_id=? AND id=?", {list,track});
  if (pos.empty()) throw std::runtime_error("歌曲已移除");
  auto neighbor = scalar(db_, direction < 0 ?
      "SELECT max(position) FROM lx_tracks WHERE list_id=? AND position<?" :
      "SELECT min(position) FROM lx_tracks WHERE list_id=? AND position>?", {list,pos});
  if (!neighbor.empty())
    db_.execute("UPDATE lx_tracks SET position=CASE WHEN position=?2 THEN ?3 ELSE ?2 END "
                "WHERE list_id=?1 AND position IN (?2,?3)", {list,pos,neighbor});
  tx.commit();
}

std::string PlaylistStore::importFile(const fs::path& source) {
  auto ext = extension(source);
  Transaction tx(db_);
  auto first = (ext == ".lxmc" || ext == ".json") ? importJson(readBackup(source)) : importDatabase(source);
  if (first.empty()) throw std::runtime_error("文件中没有可读取的歌单");
  select(first);
  tx.commit();
  return first;
}

std::string PlaylistStore::importJson(const std::string& json) {
  const auto type = scalar(db_, "SELECT json_extract(?,'$.type')", {json});
  std::string first;
  auto add = [&](const SqliteCompat::Values& row) {
    if (row[1] != "array") throw std::runtime_error("歌单缺少歌曲列表");
    auto id = insert(row[0].empty() ? "导入的歌单" : row[0], true);
    if (first.empty()) first = id;
    db_.execute("UPDATE lx_lists SET backup=json_set(?1,'$.id',CASE "
                "WHEN nullif(json_extract(?1,'$.id'),'') IS NULL OR EXISTS "
                "(SELECT 1 FROM lx_lists WHERE json_extract(backup,'$.id')=json_extract(?1,'$.id')) "
                "THEN json_extract(backup,'$.id') ELSE json_extract(?1,'$.id') END) WHERE id=?2",{row[3],id});
    db_.execute(R"sql(
      INSERT INTO lx_tracks(list_id,position,title,artist,album,duration,file_path,song_id,source,backup)
      SELECT ?1,key,json_extract(value,'$.name'),json_extract(value,'$.singer'),
             json_extract(value,'$.meta.albumName'),json_extract(value,'$.interval'),
             json_extract(value,'$.meta.filePath'),coalesce(json_extract(value,'$.id'),json_extract(value,'$.meta.songId')),
             coalesce(json_extract(value,'$.source'),CASE WHEN json_extract(value,'$.meta.filePath')<>'' THEN 'local' ELSE '' END),
             json(value)
      FROM json_each(?2)
    )sql", {id,row[2]});
  };
  if (type == "playListPart_v2") {
    db_.execute("SELECT json_extract(?1,'$.data.name'),json_type(?1,'$.data.list'),"
                "json_extract(?1,'$.data.list'),json_remove(json_extract(?1,'$.data'),'$.list')", {json}, add);
  } else if (type == "playList_v2") {
    db_.execute("SELECT json_extract(value,'$.name'),json_type(value,'$.list'),"
                "json_extract(value,'$.list'),json_remove(value,'$.list') FROM json_each(?1,'$.data')", {json}, add);
  } else throw std::runtime_error("不支持该备份类型，请选择 LX v2 歌单");
  return first;
}

std::string PlaylistStore::importDatabase(const fs::path& source) {
  SqliteCompat db;
  if (!db.openReadOnly(source)) throw std::runtime_error("无法读取 SQLite 歌单");
  const bool native = !scalar(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name='lx_lists'").empty();
  const bool hasId = native || !scalar(db, "SELECT 1 FROM pragma_table_info('playlist_songs') WHERE name='song_id'").empty();
  const bool hasBackup = native && !scalar(db,"SELECT 1 FROM pragma_table_info('lx_tracks') WHERE name='backup'").empty();
  const bool hasSource = !scalar(db,"SELECT 1 FROM pragma_table_info(?) WHERE name='source'",
                                {native ? "lx_tracks" : "playlist_songs"}).empty();
  const char* listsSql = hasBackup ? "SELECT id,name,backup FROM lx_lists ORDER BY id" :
                         native ? "SELECT id,name FROM lx_lists ORDER BY id" :
                                  "SELECT id,name FROM playlists ORDER BY name,id";
  std::string tracksSql = "SELECT title,artist,album,duration,file_path,";
  tracksSql += hasId ? "song_id," : "NULL,";
  tracksSql += hasSource ? "source," : "CASE WHEN file_path<>'' THEN 'local' ELSE '' END,";
  tracksSql += hasBackup ? "backup" : "'{}'";
  tracksSql += native ? " FROM lx_tracks WHERE list_id=? ORDER BY position" :
                        " FROM playlist_songs WHERE playlist_id=? ORDER BY position";
  std::string first;
  db.execute(listsSql, {}, [&](const auto& row) {
    auto id = insert(row[1].empty() ? "导入的歌单" : row[1], true);
    if (first.empty()) first = id;
    if (hasBackup)
      db_.execute("UPDATE lx_lists SET backup=json_set(?,'$.id',json_extract(backup,'$.id')) WHERE id=?",
                  {row[2],id});
    std::size_t position = 0;
    db.execute(tracksSql.c_str(), {row[0]}, [&](const auto& t) {
      db_.execute("INSERT INTO lx_tracks(list_id,position,title,artist,album,duration,file_path,song_id,source,backup) "
                  "VALUES(?,?,?,?,?,?,?,?,?,json(?))", {id,std::to_string(position++),t[0],t[1],t[2],t[3],t[4],t[5],t[6],t[7]});
    });
  });
  return first;
}
}
