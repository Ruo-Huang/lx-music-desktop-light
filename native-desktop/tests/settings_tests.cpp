#include "platform/windows/preferences.h"
#include "platform/windows/playback_log.h"
#include "platform/windows/download_queue.h"
#include "platform/windows/now_playing.h"
#include "audio/wav_decoder.h"
#include "audio/wav_player.h"
#include "audio/media_decoder.h"
#include <iostream>
#include <fstream>
#include <atomic>
#include <thread>
#include <chrono>

using namespace lx::platform;
using namespace lx::audio;
namespace fs=std::filesystem;
namespace online=lx::online;

void require(bool ok,const std::string& why) {
  if (!ok) throw std::runtime_error(why);
}
std::string wave(unsigned frames,int bytes) {
  std::string file;
  auto write=[&](unsigned v,int n){for (int i=0;i<n;++i) file+=char(v>>(i*8));};
  file+="RIFF";write(frames*bytes+46,4);file+="WAVEJUNK";write(1,4);write(0,2);
  file+="fmt ";write(16,4);write(1,2);write(1,2);write(44100,4);write(44100*bytes,4);
  write(bytes,2);write(bytes*8,2);file+="data";write(frames*bytes,4);
  file.append(frames*bytes,0);
  file.back()=char(0x80);
  return file;
}
void verifyDecoder(const fs::path& dir) {
  auto file=dir/"test.wav";
  for (int bytes:{2,3,4}) {
    std::ofstream(file,std::ios::binary)<<wave(8193,bytes);
    WavDecoder decoder;
    AudioBlock block;
    require(decoder.open(file,block) && block.frames==8193 && block.rate==44100,"header");
    require(decoder.read(block) && block.samples.size()==4096,"bounded read");
    require(decoder.seek(8192) && decoder.read(block) && block.samples.size()==1 &&
            block.samples[0]==-1.f && !decoder.read(block),"PCM tail and EOF");
    require(decoder.seek(0) && decoder.read(block) && block.samples.front()==0,"rewind");
  }
  std::ofstream(file,std::ios::binary)<<wave(9000,2).substr(0,55);
  AudioBlock b;
  WavDecoder bad;
  require(!bad.open(file,b),"truncated chunk");
}
void verifyLyrics() {
  LyricData raw{"[00:00.00]测试\n[00:02.00]下一行","[00:00.00]翻译","[00:00.00]Roman",
                "[00:00.00]<0,200>测<200,200>试\n[00:02.00]<0,500>下一行"};
  for (bool gbk:{false,true}) {
    auto packed=raw.serialize(true,true,true,gbk);
    auto lines=unpackLyrics(packed).lines(true);
    require(lines.size()==2 && lines[0].words.size()==2 && lines[0].highlighted(.1)==1 &&
            lines[0].highlighted(.3)==2 && lines[0].extra(true,true,true)==L"Roman  ·  翻译","LX roundtrip");
    require(lyricIndex(lines,1.99)==0 && lyricIndex(lines,2)==1,"timing");
    auto plain=unpackLyrics(raw.serialize(false,false,false,gbk)).lines(false);
    require(plain[0].second==L"测试" && plain[0].words.empty(),"plain LRC encoding");
  }
  raw.traditional();
  require(raw.lines(false).front().second==L"測試","traditional lyrics");
}
void verifyPreferences(const fs::path& dir) {
  auto file=dir/"demo.db";
  {
    lx::storage::PlaylistStore db(file);
    Preferences prefs;
    prefs.load(db);
    require(prefs[P::Animation] && prefs[P::Progress] && !prefs[P::Desktop] && !prefs[P::Resume],"defaults");
    require(!prefs[P::LogHistory] && !prefs[P::LogDuration] && prefs.logDirectory()==fs::temp_directory_path(),"logs default off");
    prefs.logDir=(dir/L"播放记录").wstring();
    prefs[P::LogHistory]=1;
    for (auto id:{P::Opacity,P::LyricSize,P::Unsung,P::Sung,P::Shadow,P::PlayFallback}) {
      prefs[id]=lyricColor(id)?RGB(37,94,120):id==P::LyricSize?36:id==P::Opacity?65:0;
      prefs.save(db,id);
    }
    prefs[P::Size]=6;
    prefs[P::Quality]=3;
    prefs[P::Resume]=1;
    prefs.font=L"宋体";
    prefs.dir=dir.wstring();
    for (auto key:{P::Size,P::Resume,P::Quality,P::Directory,P::Font,P::LogDirectory,P::LogHistory}) prefs.save(db,key);
    db.setOption(keyName(0),"0");
    db.setOption("download.concurrent","-1");
    db.setOption("online.script.甲.js","first");
    db.setOption("online.script.乙.js","second");
    db.setOption("online.script.丙.js","third");
    db.setSourceOrder({"甲.js","乙.js","丙.js"},true);
  }
  lx::storage::PlaylistStore db(file);
  require(db.sourceNames()==std::vector<std::string>{"甲.js","乙.js","丙.js"} &&
          db.option("online.name")=="甲.js","source ordering persisted after reopening");
  db.setOption("player.lastOnline",R"({"source":"wy","id":"wy_42","name":"test","meta":{"songId":42}})");
  auto song=db.lastOnline();
  require(song.size()==1 && song[0].id=="search:wy_42" && song[0].source=="wy","search track restore");
  Preferences saved;
  saved.load(db);
  require(saved[P::Resume] && saved[P::Size]==6 && saved.font==L"宋体" && saved.dir==dir.wstring() &&
          saved[P::Quality]==3 && !saved.keys[0] && saved[P::Concurrent]==1,"persistence and validation");
  require(saved[P::LogHistory] && !saved[P::LogDuration] && saved.logDirectory()==dir/L"播放记录","log preferences");
  require(saved[P::Opacity]==65 && saved[P::LyricSize]==36 && !saved[P::PlayFallback] &&
          saved[P::Unsung]==RGB(37,94,120) && saved[P::Sung]==saved[P::Unsung] &&
          saved[P::Shadow]==saved[P::Unsung],"lyric styles and fallback persisted");
  db.setOption("desktop.opacity","0");
  db.setOption("desktop.size","1024");
  db.setOption("desktop.shadow","16777216");
  saved.logDir.clear();
  saved.save(db,P::LogDirectory);
  saved.load(db);
  require(saved.logDirectory()==fs::temp_directory_path(),"restore default log folder");
  require(saved[P::Opacity]==90 && saved[P::LyricSize]==24 &&
          saved[P::Shadow]==preferences[int(P::Shadow)].initial,"invalid style defaults");
  db.setOption(preferences[int(P::Font)].key,std::string("A\0B",3));
  db.setOption(preferences[int(P::Directory)].key,std::string("\xff",1));
  saved.load(db);
  require(saved.font.empty() && saved.dir.empty() && saved[P::Size]==6,"damaged UTF-8 settings");
}
void verifyPublication(const fs::path& dir) {
  auto path=dir/"cache.lrc";
  require(publishLyrics(path,"first",false,{}),"initial lyrics");
  require(!publishLyrics(path,"change",false,{}),"sidecar overwrite");
  std::stop_source stopped;
  stopped.request_stop();
  require(!publishLyrics(path,"cancel",true,stopped.get_token()),"canceled cache update");
  auto lock=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
  require(lock!=INVALID_HANDLE_VALUE,"lock lyrics");
  auto replaced=publishLyrics(path,"second",true,{});
  CloseHandle(lock);
  require(!replaced && fs::file_size(path)==5,"cache survived failed replace");
  require(publishLyrics(path,"second",true,{}) && fs::file_size(path)==6,"retry cache update");
  for (auto& f:fs::directory_iterator(dir)) require(f.path().extension()!=".part","orphan lyric temp");
}
void verifyLogs(const fs::path& dir) {
  auto a=dir/L"日志 A", b=dir/L"日志 B";
  auto read=[](const fs::path& file) {
    std::ifstream input(file,std::ios::binary);
    require(bool(input),"open playback log");
    return std::string(std::istreambuf_iterator<char>(input),{});
  };
  auto history=a/"lx-music-history.log",duration=a/"lx-music-duration.log";
  PlaybackLog log;
  log.configure(a,false,false);
  log.sample("ignored",400);
  log.finish();
  require(!fs::exists(a),"disabled logging created files");
  log.configure(a,true,false);
  log.sample("failed",0);
  log.finish();
  log.sample("第一首\r\n测试",25);
  log.sample("第一首",100);
  log.sample("第一首",100);
  log.finish();
  log.shutdown();
  require(!fs::exists(duration) && read(history).ends_with("\t第一首  测试\r\n"),"history only");
  log.configure(a,true,true);
  log.sample("第二首",150);
  log.sample("第二首",150);
  log.restartClock();
  log.sample("第二首",1084);
  log.configure(b,true,true);
  log.sample("第二首",1627);
  log.finish();
  log.configure(b,false,true);
  log.sample("private title",3600123);
  log.shutdown();
  require(!log.takeError(),"log writer");
  auto lines=read(history);
  require(std::count(lines.begin(),lines.end(),'\n')==2 && lines[4]=='-' && lines[10]==' ' &&
          lines[23]=='\t' && lines.ends_with("\t第二首\r\n"),"ordered history and no duplicates");
  require(read(duration).ends_with("\t00:00:01.234\t第二首\r\n"),"partial play duration");
  auto times=read(b/"lx-music-duration.log");
  require(!fs::exists(b/"lx-music-history.log") && times.find("private title")==std::string::npos &&
          times.find("00:00:00.543\t第二首")!=std::string::npos && times.ends_with("01:00:00.123\r\n"),"duration privacy and directory change");
  log.configure(history,true,true); // A regular file cannot be a directory.
  log.sample("bad path",1);
  log.shutdown();
  require(log.takeError() && read(history)==lines,"write failure isolated");
}
void verifyQueue() {
  std::atomic_int inFlight{},started{};
  std::atomic_bool finish{};
  DownloadQueue queue;
  int saved=0;
  for (int i=0;i<5;++i) queue.push([&](std::stop_token stop){
    ++inFlight;
    ++started;
    while (!finish && !stop.stop_requested()) Sleep(1);
    --inFlight;
    return DownloadResult{};
  });
  auto poll=[&]{queue.poll(2,[&](auto&){++saved;},[](const auto& e){throw std::runtime_error(e);});};
  poll();
  for (int i=0;i<500 && started<2;++i) Sleep(2);
  require(inFlight==2 && started==2 && queue.size()==5,"queue bound");
  finish=true;
  for (int i=0;i<500 && queue.size();++i) {poll();Sleep(2);}
  require(saved==5 && !queue.size(),"queue drain");
  queue.push([](auto stop){while (!stop.stop_requested()) Sleep(1);return DownloadResult{};});
  poll();
  queue.shutdown();
  poll();
  require(!queue.size() && saved==5,"cancel");

  std::atomic_bool stopped{};
  try {
    DownloadQueue unwinding;
    unwinding.push([&](std::stop_token stop) {
      while (!stop.stop_requested()) Sleep(1);
      stopped=true;
      return DownloadResult{};
    });
    unwinding.poll(1,[](const auto&){},[](const auto&){});
    throw std::runtime_error("simulated UI exception");
  } catch (const std::runtime_error&) {}
  require(stopped,"queue destruction must stop outstanding workers");
}
void verifyDownload(const fs::path& dir) {
  require(online::safeComponent(L"..")==L"audio" && online::safeComponent(L"A/B")==L"A_B","safe folder");
  DownloadRequest req;
  req.prefs.dir=dir.wstring();
  req.prefs[P::Filename]=1;
  req.prefs[P::Fallback]=1;
  req.prefs[P::ByList]=1;
  req.prefs[P::NetLyrics]=0;
  req.prefs[P::NetCover]=0;
  req.prefs[P::Lrc]=1;
  req.prefs[P::Encoding]=1;
  req.list=L"我的/列表";
  req.song.title="曲目";
  req.song.artist="艺术家";
  req.song.onlineJson=R"({"source":"wy","meta":{"songId":123}})";
  req.song.filePath=lx::storage::utf8Path(dir/"mock.wav");
  std::ofstream(dir/"mock.lrc")<<"[00:00.00]简体歌词";
  req.prefs[P::Traditional]=1;
  auto script=online::Script{"test",R"js(
    lx.on('request',async ({action})=>action==='lyric'?{lyric:'[00:00.00]Test'}:'https://example.com/demo')
    lx.send('inited',{sources:{wy:{type:'music',actions:['musicUrl','lyric'],qualitys:['128k']}}})
  )js"};
  req.sources.push_back(std::make_shared<online::SourceSession>(online::Script{"bad","throw Error('no')"}));
  req.sources.push_back(std::make_shared<online::SourceSession>(script));
  require(req.sources.back()->lyrics(req.song.onlineJson,{},{}).find("Test")!=std::string::npos,"lyric action");
  int transfers=0;
  auto run=[&]{return saveDownload(req,{}, {},[&](auto&,auto& sink){
    ++transfers;
    auto data=wave(4410,2);
    sink(data.data(),data.size());
  });};
  auto saved=run();
  require(saved.path==dir/L"我的_列表"/L"艺术家 - 曲目.wav" && fs::exists(saved.path),"name and fallback");
  require(embeddedLyrics(saved.path).find("簡體歌詞")!=std::string::npos,"embedded lyrics");
  auto sidecar=fs::path(saved.path).replace_extension(L".lrc");
  std::ifstream file(sidecar,std::ios::binary);
  std::string raw((std::istreambuf_iterator<char>(file)),{});
  require(unpackLyrics(raw).original.find("簡體歌詞")!=std::string::npos,"GBK sidecar");
  require(run().path.empty() && transfers==1,"skip before transfer");
  req.prefs[P::SkipExists]=0;
  require(run().path.filename()==L"艺术家 - 曲目 (1).wav","suffix");
}
void verifyPlayback(const fs::path& path) {
  WavPlayer player;
  player.setVolume(0);
  std::string reason;
  if (!player.start(path,&reason,{},true)) throw std::runtime_error(reason);
  Sleep(400);
  require(!player.failed() && player.positionFrames()>0 && player.totalFrames()>0,"device playback");
  player.setPaused(true);
  Sleep(120);
  auto before=player.positionFrames(),played=player.playedMs();
  Sleep(130);
  require(player.positionFrames()==before,"paused clock");
  for (double at:{.2,.8,.15,.51}) {
    player.seekFraction(at);
    Sleep(140);
    require(!player.failed() && std::abs(double(player.positionFrames())/player.totalFrames()-at)<.01,"seek");
  }
  require(played && player.playedMs()==played,"no time for pause or seek");
  player.setPaused(false);
  Sleep(320);
  require(!player.failed() && player.positionFrames()>player.totalFrames()*.51,"resume");
  player.seekFraction(1.-.6*player.sampleRate()/player.totalFrames());
  for (int i=0;i<50 && !player.ended() && !player.failed();++i) Sleep(100);
  require(player.ended() && !player.failed(),"natural end");
  require(player.playedMs()>played+500 && player.playedMs()<played+2500,"listening time excludes seeking");
  // Reopen directly from a completed track, then from an explicit stop.
  for (bool fullStop:{false,true}) {
    if (fullStop) {
      player.stop();
      require(!player.sampleRate() && !player.playedMs() && !player.ended(),"clear track state");
    }
    require(player.start(path,&reason),"restart after playback");
    for (int i=0;i<100 && !player.playedMs();++i) Sleep(10);
    require(!player.failed() && !player.ended() && player.playedMs()>0,"reopened audio clock");
  }
  player.stop();
  if (path.extension()==".flac") {
    MediaDecoder decoder;
    AudioBlock block;
    require(decoder.open(path,block),"FLAC open");
    auto last=block.frames-block.rate/2;
    require(decoder.seek(last),"FLAC tail seek");
    uint64_t frames=0;
    while (decoder.read(block)) frames+=block.samples.size()/block.channels;
    require(frames==block.rate/2,"FLAC exact PCM tail");
  }
  std::cout<<path.extension().string()<<" playback, pause, seek, tail OK\n";
}
int main(int argc,char** argv) try {
  auto dir=fs::temp_directory_path()/("lx-settings-"+std::to_string(GetTickCount64()));
  require(fs::create_directory(dir),"test folder");
  verifyDecoder(dir);
  verifyLyrics();
  verifyPreferences(dir);
  verifyPublication(dir);
  verifyLogs(dir);
  verifyQueue();
  verifyDownload(dir);
  for (int i=1;i<argc;++i) {
    auto path=fs::path(argv[i]);
    verifyPlayback(path);
    auto copy=dir/path.filename();
    fs::copy_file(path,copy,fs::copy_options::overwrite_existing);
    if (copy.extension()==".flac") {
      auto broken=dir/"truncated.flac";
      fs::copy_file(copy,broken);
      fs::resize_file(broken,fs::file_size(copy)/2);
      MediaDecoder decoder;
      AudioBlock block;
      require(decoder.open(broken,block) && block.frames,"FLAC fixture header");
      bool rejected=false;
      try {while (decoder.read(block)) {}}
      catch (const std::runtime_error&) {rejected=true;}
      require(rejected,"truncated FLAC incorrectly reported normal end");
    }
    require(tagDownload(copy,"[00:00.00]原生版测试",{}),"write local copy");
    require(embeddedLyrics(copy).find("原生版测试")!=std::string::npos,"read local copy");
  }
  // Windows can briefly retain a handle on a newly closed media file.
  // Close enumeration handles before deleting. Bound retries per file and
  // report the exact failure instead of looping inside recursive removal.
  std::vector<fs::path> created{dir};
  for (auto& entry:fs::recursive_directory_iterator(dir)) created.push_back(entry.path());
  for (auto it=created.rbegin();it!=created.rend();++it) {
    std::error_code ec;
    for (int n=0;n<20;++n) {
      fs::remove(*it,ec);
      if (!ec) break;
      Sleep(50);
    }
    if (ec) throw fs::filesystem_error("cleanup fixture",*it,ec);
  }
  std::cout<<"Native preference checks passed\n";
  return 0;
} catch (const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
