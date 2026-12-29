#include "storage/playlist_store.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace lx::core;
using namespace lx::storage;
namespace fs=std::filesystem;
static void check(bool ok,const char* message) {
  if (!ok) throw std::runtime_error(message);
}
static void playbackCases() {
  PlaybackOrder order;
  using enum PlayMode;
  using enum Advance;
  check(!order.next(ListLoop,0,{},Finished),"empty playback");
  check(order.next(ListLoop,3,2,Finished)==0,"loop end");
  check(order.next(Sequential,3,1,Finished)==2,"sequential advance");
  check(!order.next(Sequential,3,2,Finished),"sequential stop");
  check(order.next(SingleLoop,3,1,Finished)==1,"repeat current");
  check(!order.next(None,3,1,Finished),"off stops");
  for (auto mode:{ListLoop,Sequential,SingleLoop,None}) {
    check(order.next(mode,3,0,Previous)==2,"manual previous");
    check(order.next(mode,3,2,Next)==0,"manual next");
  }
  check(order.next(Random,1,0,Finished)==0,"one track");
  for (int n=0;n<50;++n) {
    order.reset();
    std::size_t index=2;
    std::set<std::size_t> played{index};
    for (int i=0;i<8;++i) {
      auto previous=index;
      index=order.next(Random,9,index,Finished).value();
      check(index<9 && !played.contains(index),"shuffle without repeats");
      played.insert(index);
      check(order.next(Random,9,index,Previous)==previous,"random previous");
      check(order.next(Random,9,previous,Next)==index,"random forward history");
    }
    check(order.next(Random,9,index,Finished)!=index,"shuffle cycle boundary");
  }
}

static void sortCases() {
  std::vector<Track> tracks{
    {"1","B","C","A","10:01","","","wy"},
    {"2","A","B","C","2:09","","","local"},
    {"3","C","A","B","1:00:00","","","kg"}
  };
  auto verify=[&](SortField field,Indices expected) {
    check(sortedOrder(tracks,field,SortDirection::Ascending)==expected,"ascending order");
    std::reverse(expected.begin(),expected.end());
    check(sortedOrder(tracks,field,SortDirection::Descending)==expected,"descending order");
  };
  verify(SortField::Title,{1,0,2});
  verify(SortField::Album,{0,2,1});
  verify(SortField::Artist,{2,1,0});
  verify(SortField::Duration,{1,0,2});
  verify(SortField::Source,{2,1,0});
  auto shuffle=sortedOrder(tracks,SortField::Source,SortDirection::Random);
  check(!std::is_sorted(shuffle.begin(),shuffle.end()),"shuffle changes order");
  std::sort(shuffle.begin(),shuffle.end());
  check(shuffle==Indices{0,1,2},"shuffle retains tracks");
  tracks.push_back(tracks[0]);
  tracks.back().title=" b ";
  tracks.push_back(tracks[1]);
  tracks.push_back(tracks[1]);
  tracks.back().title="A (live)";
  check(duplicateGroups(tracks)==std::vector<Indices>{{0,3},{1,4}},"groups by name only");
}

static void storageCases(const fs::path& dir) {
  auto path=dir/u8"持久化.db";
  auto input=dir/"in.json";
  auto json=dir/u8"导出.json";
  auto all=dir/"all.json";
  std::ofstream(input) << R"json({"type":"playListPart_v2","data":{"name":"歌单","id":"userlist_a","source":"wy","sourceListId":"xyz","list":[
    {"id":"wy_11","source":"wy","name":"同名","interval":"10:00","singer":"B","meta":{"albumName":"录音室","songId":11,"_qualitys":{"128k":{"size":"a"}},"qualitys":[{"type":"128k"}],"extra":"kept"}},
    {"id":"local_2","source":"local","name":"同名","interval":"2:00","singer":"A","meta":{"albumName":"现场","filePath":"D:\\one.mp3","ext":"mp3"}},
    {"id":"kg_12","source":"kg","name":"Other","interval":"3:10","singer":"C","meta":{"songId":"12","hash":"abc"}}
  ]}})json";
  std::string id;
  {
    PlaylistStore store(path);
    check(store.playMode()==PlayMode::ListLoop,"default mode");
    store.setPlayMode(PlayMode::SingleLoop);
    store.recordDownload(Track{"","test","artist","album","03:21","",""} , input);
    store.recordDownload(Track{"","download","artist","album","03:21","",""} , input);
    store.setOption("network.cover","0");
    store.setOption("network.lyrics","1");
    id=store.importFile(input);
    store.sort(id,SortField::Duration,SortDirection::Ascending);
    store.rename(id,"新歌单");
    store.exportFile(json,id);
    store.exportFile(all,"");
    PlaylistStore copy(":memory:",false);
    copy.importFile(all);
    check(copy.lists().size()==2 && copy.lists().back().name=="新歌单","whole library roundtrip");
    auto songs=copy.tracks(copy.lists().back().id);
    check(songs.size()==3 && songs[1].source=="kg" && songs[2].source=="wy","preserve sources");
    SqliteCompat parser;
    check(parser.openLibrary(":memory:"),"test SQLite");
    std::ifstream in(json);
    std::string data((std::istreambuf_iterator<char>(in)),{});
    bool validated=false;
    parser.execute("SELECT json_extract(?1,'$.type'),json_extract(?1,'$.data.sourceListId'),"
                   "json_extract(?1,'$.data.list[2].meta.extra'),json_extract(?1,'$.data.list[2].meta.songId'),"
                   "json_extract(?1,'$.data.list[2].meta._qualitys.128k.size'),"
                   "json_type(?1,'$.data.list[1].meta.qualitys'),json_type(?1,'$.data.list[1].meta._qualitys')",
                   {data},[&](const auto& row){
      validated=row==SqliteCompat::Values{"playListPart_v2","xyz","kept","11","a","array","object"};
    });
    check(validated,"old LX reader metadata");
#ifdef LX_WITH_ZLIB
    auto gz=dir/u8"单歌单.lxmc";
    store.exportFile(gz,id);
    PlaylistStore roundtrip(":memory:",false);
    check(roundtrip.tracks(roundtrip.importFile(gz)).size()==3,"LXMC round trip");
#endif
  }
  {
    PlaylistStore store(path);
    check(store.playMode()==PlayMode::SingleLoop,"restore mode");
    auto downloads=store.downloads();
    check(downloads.size()==1 && downloads[0].title=="download" && downloads[0].source=="local","download history");
    store.forgetDownload(downloads.front().id);
    check(store.downloads().empty() && fs::exists(input),"removing history preserves file");
    check(store.option("network.cover")=="0" && store.option("network.lyrics")=="1","independent network settings");
    auto sorted=store.tracks(id);
    check(sorted[0].songId=="local_2" && sorted[2].songId=="wy_11","persist sort");
    check(duplicateGroups(sorted)==std::vector<Indices>{{0,2}},"same name different artists");
    store.removeTracks(id,{sorted[2].id});
    auto remaining=store.tracks(id);
    check(remaining.size()==2 && remaining[0].songId=="local_2","remove only checked rows");
    std::ofstream(input) << R"({"type":"playListPart_v2","data":{"name":"bad","list":[{"name":"missing"}]}})";
    auto bad=store.importFile(input);
    auto oldSize=fs::file_size(json);
    bool failed=false;
    try {store.exportFile(json,bad);} catch (...) {failed=true;}
    check(failed && fs::file_size(json)==oldSize,"failed export preserves previous file");
  }
}
int main() try {
  playbackCases();
  sortCases();
  auto dir=fs::temp_directory_path()/("lx-actions-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  check(fs::create_directory(dir),"create test folder");
  storageCases(dir);
  fs::remove_all(dir);
  std::cout<<"Playback, sorting, duplicate review and backup cases passed\n";
  return 0;
} catch (const std::exception& error) {
  std::cerr<<error.what()<<'\n';
  return 1;
}
