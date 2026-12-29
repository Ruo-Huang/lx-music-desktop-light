#include "playlist_store.h"
#include <array>
#include <fstream>
#include <stdexcept>
#include <unordered_set>
#ifdef LX_WITH_ZLIB
#include <zlib.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

namespace lx::storage {
namespace fs = std::filesystem;
namespace {
// Write one track at a time so that exporting a large library does not build a second library in RAM.
class BackupWriter {
 public:
  BackupWriter(const fs::path& path,bool gzip) : gzip_(gzip), stream_(path,std::ios::binary) {
    stream_.exceptions(std::ios::badbit | std::ios::failbit);
#ifdef LX_WITH_ZLIB
    if (gzip_ && deflateInit2(&z_,Z_DEFAULT_COMPRESSION,Z_DEFLATED,MAX_WBITS+16,8,Z_DEFAULT_STRATEGY)!=Z_OK)
      throw std::runtime_error("无法初始化 LXMC 压缩器");
#else
    if (gzip_) throw std::runtime_error("未启用 zlib，请选择 JSON 导出");
#endif
  }
  void write(const std::string& chunk) {
    bytes_+=chunk.size();
    if (bytes_>64*1024*1024) throw std::runtime_error("歌单超过 64 MiB，请分歌单导出");
    if (!gzip_) stream_.write(chunk.data(),chunk.size());
#ifdef LX_WITH_ZLIB
    else {
      z_.next_in=reinterpret_cast<Bytef*>(const_cast<char*>(chunk.data()));
      z_.avail_in=static_cast<uInt>(chunk.size());
      while (z_.avail_in) compress(Z_NO_FLUSH);
    }
#endif
  }
  void finish() {
#ifdef LX_WITH_ZLIB
    if (gzip_) while (compress(Z_FINISH)!=Z_STREAM_END) {}
#endif
    stream_.close();
  }
  ~BackupWriter() {
#ifdef LX_WITH_ZLIB
    if (gzip_) deflateEnd(&z_);
#endif
  }
 private:
  bool gzip_;
  std::ofstream stream_;
  std::size_t bytes_=0;
#ifdef LX_WITH_ZLIB
  z_stream z_{};
  std::array<Bytef,32768> buffer_{};
  int compress(int flush) {
    z_.next_out=buffer_.data();
    z_.avail_out=static_cast<uInt>(buffer_.size());
    int rc=deflate(&z_,flush);
    if (rc!=Z_OK && rc!=Z_STREAM_END) throw std::runtime_error("LXMC 压缩失败");
    stream_.write(reinterpret_cast<char*>(buffer_.data()),buffer_.size()-z_.avail_out);
    return rc;
  }
#endif
};

void writeList(SqliteCompat& db, BackupWriter& out, const std::string& list) {
  std::string header;
  db.execute("SELECT json_set(json_remove(backup,'$.list'),'$.name',name) FROM lx_lists WHERE id=?",
             {list},[&](const auto& row){header=row[0];});
  if (header.empty() || header.back()!='}') throw std::runtime_error("找不到要导出的歌单");
  header.pop_back();
  out.write(header+R"(,"list":[)");
  bool first=true;
  std::unordered_set<std::string> ids;
  db.execute(R"sql(
    SELECT id,coalesce(nullif(song_id,''),file_path),title,artist,album,duration,file_path,source,backup
    FROM lx_tracks WHERE list_id=? ORDER BY position,id
  )sql",{list},[&](const auto& row){
    auto songId=row[1];
    if (row[7].empty() || songId.empty() || (row[7]=="local" && row[6].empty()) ||
        (row[7]!="local" && row[8]=="{}"))
      throw std::runtime_error("歌单中有歌曲缺少来源或原始信息，请从原版 LXMC 重新导入后导出");
    // LX filters repeated IDs on import. Keep both user-selected records when IDs coincide.
    while (!ids.insert(songId).second) songId+="__"+row[0];
    fs::path path(reinterpret_cast<const char8_t*>(row[6].c_str()));
    auto ext=utf8Path(path.extension());
    if (!ext.empty()) ext.erase(0,1);
    auto name=row[2].empty() ? utf8Path(path.stem()) : row[2];
    if (name.empty()) throw std::runtime_error("无法导出缺少名称的歌曲");
    if (!first) out.write(",");
    first=false;
    db.execute(R"sql(
      SELECT json_insert(json_set(?1,'$.id',?2,'$.name',?3,'$.singer',?4,'$.source',?5,
                      '$.interval',nullif(?6,'')),
             '$.meta.albumName',?7,'$.meta.songId',?8,
             CASE WHEN ?5='local' THEN '$.meta.filePath' ELSE '$.meta._qualitys' END,
             CASE WHEN ?5='local' THEN ?9 ELSE json('{}') END,
             CASE WHEN ?5='local' THEN '$.meta.ext' ELSE '$.meta.qualitys' END,
             CASE WHEN ?5='local' THEN ?10 ELSE json('[]') END)
    )sql",{row[8],songId,name,row[3],row[7],row[5],row[4],row[7]=="local" ? row[6] : row[1],row[6],ext},
      [&](const auto& encoded){out.write(encoded[0]);});
  });
  out.write("]}");
}
}

void PlaylistStore::exportFile(const fs::path& path,const std::string& list) {
  auto extension=path.extension();
  bool gzip=extension==".lxmc" || extension==".LXMC";
  if (!gzip && extension!=".json") throw std::runtime_error("请使用 .lxmc 或 .json 扩展名");
  std::string nonce;
  db_.execute("SELECT hex(randomblob(12))",{},[&](const auto& row){nonce=row[0];});
  auto temp=path;
  temp+="."+nonce+".tmp";
  try {
    BackupWriter out(temp,gzip);
    if (!list.empty()) {
      out.write(R"({"type":"playListPart_v2","data":)");
      writeList(db_,out,list);
    } else {
      out.write(R"({"type":"playList_v2","data":[)");
      bool first=true;
      for (const auto& item:lists()) {
        if (!first) out.write(",");
        writeList(db_,out,item.id);
        first=false;
      }
      out.write("]");
    }
    out.write("}");
    out.finish();
#ifdef _WIN32
    if (!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
      throw std::runtime_error("无法保存歌单，请关闭占用目标文件的程序或换个位置");
#else
    fs::rename(temp,path);
#endif
  } catch (...) {
    std::error_code ec;
    fs::remove(temp,ec);
    throw;
  }
}
}
