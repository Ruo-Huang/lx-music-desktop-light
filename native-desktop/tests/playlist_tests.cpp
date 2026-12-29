#include "storage/playlist_store.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef LX_WITH_ZLIB
#include <zlib.h>
#endif

namespace fs = std::filesystem;
using namespace lx::storage;
static void check(bool ok, const char* label) {
  if (!ok) throw std::runtime_error(label);
}
template<class Function>
static void expectFailure(Function action) {
  try { action(); } catch (const std::runtime_error&) { return; }
  throw std::runtime_error("expected rejection");
}

int main(int argc, char** argv) try {
  const auto dir = fs::temp_directory_path() / ("lx-test-" +
      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  check(fs::create_directory(dir), "new test directory");
  auto path = dir / u8"测试歌单.db";
  auto a = dir / u8"第一首's.WAV", b = dir / "other.mp3";
  std::ofstream(a) << "test";
  std::ofstream(b) << "test";
  std::string id, other;
  {
    PlaylistStore store(path);
    check(store.lists().size() == 1, "first run");
    id = store.create(" A's 音乐 ");
    other = store.create("另一张");
    expectFailure([&]{ store.create("  "); });
    expectFailure([&]{ store.rename(other, "A's 音乐"); });
    store.rename(id, "新歌单");
    check(store.addFiles(id,{a,b,a,dir/"missing.mp3",path}) == 2, "local import");
    check(store.addFiles(id,{a,b}) == 0, "duplicate import");
    auto tracks = store.tracks(id);
    check(tracks.size()==2 && tracks[0].filePath == utf8Path(a), "unicode path");
    store.moveTrack(id,tracks[1].id,-1);
    store.removeTrack(other,tracks[0].id);
    store.select(id);
  }
  {
    PlaylistStore store(path);
    check(store.active()==id && store.lists().at(1).name=="新歌单", "restore list and name");
    auto tracks = store.tracks(id);
    check(tracks.size()==2 && tracks[0].title=="other", "restore order");
    store.moveTrack(id,tracks[0].id,1);
    store.removeTrack(id,tracks[0].id);
    check(store.tracks(id).size()==1 && store.tracks(other).empty(), "remove isolated");
    check(store.copyTrack(tracks[1].id,other), "copy to other playlist");
    check(!store.copyTrack(tracks[1].id,other), "prevent duplicate copies");
    store.erase(id);
    check(store.active()!=id && store.tracks(id).empty() && fs::exists(a), "non-destructive delete");
    check(store.tracks(other).at(0).filePath==utf8Path(a), "copy survives removal of source");
    PlaylistStore copy(":memory:",false);
    copy.importFile(path);
    check(copy.lists().size()==2 && copy.tracks(copy.lists().back().id).at(0).filePath==utf8Path(a),
          "read native database without changing original");
    auto json = dir / "backup.json";
    std::ofstream(json) << R"({"type":"playList_v2","data":[{"name":"一","list":[]},{"name":"二"}]})";
    expectFailure([&]{ store.importFile(json); });
    check(store.lists().size()==2, "partial import rollback");
    std::ofstream(json) << R"({"type":"playList_v2","data":[{"name":"一","list":[]},{"name":"二","list":[{"name":"歌","id":33,"meta":{"filePath":"曲.mp3"}}]}]})";
    auto first = store.importFile(json);
    check(store.active()==first && store.lists().size()==4, "multi list import");
    auto last = store.tracks(store.lists().back().id);
    check(last.size()==1 && last[0].songId=="33" && last[0].filePath=="曲.mp3", "track metadata");
    store.importFile(json);
    check(store.lists().back().name=="二 (2)", "collision suffix");
#ifdef LX_WITH_ZLIB
    auto gz = dir / "backup.lxmc";
    const std::string part = R"({"type":"playListPart_v2","data":{"name":"测试","list":[{"name":"song"}]}})";
    std::string compressed(1024, '\0');
    z_stream z{};
    check(deflateInit2(&z,1,Z_DEFLATED,31,8,Z_DEFAULT_STRATEGY)==Z_OK,"init gzip");
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(part.data()));
    z.avail_in = static_cast<uInt>(part.size());
    z.next_out = reinterpret_cast<Bytef*>(compressed.data());
    z.avail_out = static_cast<uInt>(compressed.size());
    check(deflate(&z,Z_FINISH)==Z_STREAM_END,"compress fixture");
    compressed.resize(z.total_out);
    deflateEnd(&z);
    std::ofstream(gz,std::ios::binary) << compressed;
    check(store.tracks(store.importFile(gz)).size()==1,"gzip import");
    fs::resize_file(gz,compressed.size()-4);
    expectFailure([&]{ store.importFile(gz); });
#endif
    auto source = dir / "external.db";
    {
      SqliteCompat db;
      check(db.openLibrary(source), "sqlite fixture");
      db.execute("CREATE TABLE playlists(id TEXT, name TEXT)");
      db.execute("INSERT INTO playlists VALUES(?,?)", {"a'b","SQL"});
      db.execute("CREATE TABLE playlist_songs(playlist_id, position, title,artist,album,duration,file_path)");
      db.execute("WITH RECURSIVE n(i) AS (VALUES(1) UNION ALL SELECT i+1 FROM n WHERE i<2100) "
                 "INSERT INTO playlist_songs SELECT ?,i,i,'','','','' FROM n", {"a'b"});
    }
    auto large = store.tracks(store.importFile(source));
    check(large.size()==2100 && large.back().title=="2100","all rows and quoted ID");
    if (argc == 3 || argc == 4) {
      auto sampleId = store.importFile(argv[1]);
      auto lxmc = store.tracks(sampleId);
      auto sql = store.tracks(store.importFile(argv[2]));
      check(lxmc.size()==1235 && lxmc.size()==sql.size(), "sample count");
      for (std::size_t i=0; i<lxmc.size(); ++i) {
        const auto& x=lxmc[i]; const auto& y=sql[i];
        check(x.title==y.title && x.artist==y.artist && x.album==y.album &&
              x.filePath==y.filePath && x.duration==y.duration && x.songId==y.songId,"sample mismatch");
      }
      std::cout << "LXMC and SQLite: 1235 tracks match in order\n";
      if (argc == 4) {
        check(!fs::exists(argv[3]), "provide a fresh export test path");
        store.exportFile(argv[3],sampleId);
        PlaylistStore roundtrip(":memory:",false);
        auto restored=roundtrip.tracks(roundtrip.importFile(argv[3]));
        check(restored.size()==lxmc.size(), "sample export/import");
        for (std::size_t i=0;i<lxmc.size();++i)
          check(restored[i].songId==lxmc[i].songId && restored[i].filePath==lxmc[i].filePath,
                "sample export order");
      }
    }
  }
  fs::remove_all(dir);
  std::cout << "Playlist tests passed\n";
  return 0;
} catch (const std::exception& ex) {
  std::cerr << ex.what() << '\n';
  return 1;
}
