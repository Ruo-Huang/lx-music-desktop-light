#include "online/service.h"
#include "audio/stream_player.h"
#include "platform/windows/ui_jobs.h"
#include "storage/playlist_store.h"
#include <windows.h>
#include <objbase.h>
#include <chrono>
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>
#include <stdexcept>
#include <map>

using namespace lx::online;
namespace fs=std::filesystem;
void check(bool success,const std::string& reason) {
  if (!success) throw std::runtime_error(reason);
}
template<class F> void reject(F fn) {
  try {fn();} catch (const std::exception&) {return;}
  throw std::runtime_error("expected request to fail");
}
static const std::map<std::string,std::string> samples{
  {"wy",R"({"result":{"songs":[{"id":1,"name":"测试","artists":[{"name":"Artist"}],"album":{"name":"A"},"duration":123000}]}})"},
  {"tx",R"({"req":{"data":{"body":{"song":{"list":[{"mid":"test","id":1,"name":"测试","singer":[{"name":"Artist"}],"album":{"name":"A"},"interval":123}]}}}}})"},
  {"kg",R"({"data":{"lists":[{"Audioid":1,"FileHash":"abcd","OriSongName":"测试","Singers":[{"name":"Artist"}],"AlbumName":"A","Duration":123}]}})"},
  {"kw",R"({"abslist":[{"MUSICRID":"MUSIC_1","SONGNAME":"测试","ARTIST":"Artist","ALBUM":"A","DURATION":"123"}]})"},
  {"mg",R"({"songResultData":{"resultList":[[{"songId":"1","copyrightId":"c","name":"测试","singerList":[{"name":"Artist"}],"album":"A","duration":123}]]}})"}
};
void verifyLxApi() {
  Script script{"compat.js",R"js(/**
   * @name 测试音源
   * @version 1.2.3
   * @author test
   * @description Fixture
   * @homepage https://example.org/
   */
    const {on,send,request,EVENT_NAMES,utils,currentScriptInfo}=globalThis.lx
    if (lx.env!=='desktop' || lx.version!=='2.0.0' || currentScriptInfo.author!=='test' ||
        currentScriptInfo.name!=='测试音源' || currentScriptInfo.description!=='Fixture' ||
        currentScriptInfo.version!=='1.2.3' || currentScriptInfo.homepage!=='https://example.org/')
      throw Error('metadata')
    const sources={}
    for (const id of ['kw','kg','tx','wy','mg'])
      sources[id]={type:'music',actions:['musicUrl'],qualitys:['128k','320k']}
    on(EVENT_NAMES.request,async function({source,action,info:{type,musicInfo:m}}) {
      if (this!==lx || action!=='musicUrl' || m.source!==source || !m.songmid || m.id || m.meta ||
          !m.typeUrl || !m._types || !Array.isArray(m.types)) throw Error('musicInfo')
      if (source==='kg' && (m.hash!=='abcd'||m._types['128k'].hash!=='abcd')) throw Error('kg')
      if (source==='tx' && (m.songmid!=='test'||m.songId!==1)) throw Error('tx')
      if (source==='mg' && m.copyrightId!=='c') throw Error('mg')
      return new Promise((ok,fail)=>request('https://example.org/resolve',{},(err,response,body)=>{
        if (err) return fail(err)
        if (body?.code===1405) return fail(Error('获取匿名Token失败: '+JSON.stringify(body)))
        if (!body?.url) return fail(Error())
        if (response.statusMessage!=='OK'||response.bytes!==response.raw.length||
            JSON.parse(utils.buffer.bufToString(response.raw)).url!==body.url) return fail(Error('raw'))
        ok(body.url)
      }))
    }).then(()=>setTimeout(()=>send(EVENT_NAMES.inited,{sources}),2))
  )js"};
  auto reply=[](const Request&) {
    return Response{200,R"({"url":"https://example.org/silence.wav"})","HTTP/1.1 200 OK\r\n"};
  };
  for (auto& [id,data]:samples) {
    auto result=search(id,"测试",1,[&](const auto&){return Response{200,data,{}};}).at(0);
    check(resolve(script,result.onlineJson,"auto",reply).quality=="128k","missing quality map "+id);
  }
  auto kw=search("kw","测试",1,[](const auto&){
    return Response{200,R"({"abslist":[{"MUSICRID":"MUSIC_1","SONGNAME":"A","N_MINFO":"level:exhigh,bitrate:320,format:mp3,size:4.5M;level:standard,bitrate:128,format:mp3,size:2M"}]})",{}};
  }).at(0);
  check(resolve(script,kw.onlineJson,"auto",reply).quality=="320k","track and source support 320k");
  for (auto [body,expected]:std::map<std::string,std::string>{
        {R"({"msg":"非法appId参数","code":1405,"token":"private"})","appId"},
        {R"({"code":503})","503"},{"{}","脚本没有提供失败原因"}}) {
    std::string message;
    try {resolve(script,kw.onlineJson,"auto",[&](const Request&){return Response{200,body,{}};});}
    catch (const std::exception& e) {message=e.what();}
    check(message.find(expected)!=std::string::npos && message.find("private")==std::string::npos,"opaque error or leaked response");
  }
}
void verifySession() {
  Script script{"session.js",R"js(
    let ready=false
    const start=()=>new Promise((ok,fail)=>lx.request('https://example.com/probe',{},
      (err,r)=>err?fail(err):ok(r.body.ready)))
    Promise.all([start(),start(),start()]).then(values=>{ready=values.every(Boolean)})
    lx.on('request',async ({info})=>{
      if (!ready) throw Error('request before initialization')
      return 'https://example.org/'+info.musicInfo.songmid+'/'+info.type
    })
    lx.send('inited',{sources:{wy:{type:'music',actions:['musicUrl'],qualitys:['128k','320k']}}})
  )js"};
  std::atomic_int probes{0};
  auto fetch=[&](const Request&){
    ++probes;
    return Response{200,R"({"ready":true})",{}};
  };
  SourceSession session(script);
  std::string a=R"({"source":"wy","meta":{"songId":1}})", b=R"({"source":"wy","meta":{"songId":2}})";
  auto first=session.resolve(a,"auto",fetch);
  check(!first.cached && first.url=="https://example.org/1/128k","initial session");
  auto next=std::async(std::launch::async,[&]{return session.resolve(b,"auto",fetch);}).get();
  check(!next.cached && next.url=="https://example.org/2/128k","shared session, distinct tracks");
  check(session.resolve(a,"auto",fetch).cached,"session replay");
  check(session.resolve(a,"320k",fetch).quality=="320k","quality cache separation");
  session.clearCache();
  check(!session.resolve(a,"auto",fetch).cached && probes==1,"session initialization count");
  std::stop_source canceled;
  canceled.request_stop();
  reject([&]{session.resolve(a,"auto",fetch,canceled.get_token());});
  Script rate{"rate.js",R"js(
    lx.on('request',()=>new Promise((ok,fail)=>lx.request('https://example.org/resolve',{},
      (err,resp)=>err?fail(err):fail(Error()))))
    lx.send('inited',{sources:{wy:{type:'music',actions:['musicUrl'],qualitys:['128k']}}})
  )js"};
  SourceSession limited(rate);
  std::atomic_int attempts{0};
  for(int i=0;i<2;++i) {
    std::string failure;
    try {
      limited.resolve(a,"auto",[&](const Request&){
        ++attempts;
        return Response{429,"{}","Retry-After: 60\r\n"};
      });
    } catch(const std::exception& e){failure=e.what();}
    check(failure.find("429")!=std::string::npos,"rate limit not surfaced");
  }
  check(attempts==1,"server backoff ignored");
  std::stop_source cancelRetry;
  bool waiting=false;
  reject([&]{
    limited.resolvePlayback(a,"auto",[&](const Request&){
      ++attempts;
      return Response{429,"{}",{}};
    },cancelRetry.get_token(),[&](int seconds){
      waiting=seconds==60;
      cancelRetry.request_stop();
    });
  });
  check(waiting && attempts==1,"cancel 429 cooldown without sending another request");
}
void verifySupersededSearch() {
  using Jobs=lx::platform::UiJobs;
  Jobs jobs;
  int applied=0;
  auto fail=[](const auto& s){throw std::runtime_error(s);};
  auto kind=Jobs::Kind::Search;
  jobs.start(kind,[&](std::stop_token stop) {
    while (!stop.stop_requested()) std::this_thread::yield();
    return [&]{applied+=100;};
  },fail);
  jobs.start(kind,[&](std::stop_token) {return [&]{++applied;};},fail);
  for (int i=0;i<200 && jobs.busy(kind);++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    jobs.poll();
  }
  for (int i=1;i<=128;++i) {
    jobs.start(Jobs::Kind::Lyrics,[&,i](std::stop_token){return [&,i]{applied+=i;};},fail);
    jobs.start(Jobs::Kind::Cover,[&](std::stop_token){return [&]{applied+=1000;};},fail);
  }
  jobs.cancel(Jobs::Kind::Cover);
  for (int i=0;i<500 && jobs.busy(Jobs::Kind::Lyrics);++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    jobs.poll();
  }
  jobs.shutdown();
  check(applied==129,"stale or missing UI result after rapid switching");
}

// Optional on a desktop with audio output. The fixture serves only synthesized silence.
void verifyStream(int port) {
  check(port>0 && port<65536,"port");
  check(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM initialization");
  struct Cleanup { ~Cleanup(){ CoUninitialize(); } } cleanup;
  lx::audio::StreamPlayer stream;
  auto row=search("wy","测试",1,[](const auto&){return Response{200,samples.at("wy"),{}};}).at(0);
  Script script{"fixture.js",R"js(
    lx.on(lx.EVENT_NAMES.request,({info})=>new Promise((resolve,reject)=>{
      if (!info.musicInfo.songmid) return reject(Error('songmid'))
      lx.request('https://example.org/fixture',{},(err,r)=>err?reject(err):resolve(r.body.url))
    }))
    lx.send(lx.EVENT_NAMES.inited,{sources:{wy:{type:'music',actions:['musicUrl'],qualitys:['128k']}}})
  )js"};
  const auto url="http://127.0.0.1:"+std::to_string(port)+"/silence.wav";
  auto result=resolve(script,row.onlineJson,"auto",[&](const auto&){
    return Response{200,"{\"url\":\""+url+"\"}",{}};
  });
  check(result.url==url,"script to player URL");
  check(stream.start(std::wstring(result.url.begin(),result.url.end()),0),"stream startup");
  auto wait=[&](auto ready) {
    auto end=GetTickCount64()+8000;
    do {
      MSG msg{};
      while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      check(!stream.failed(),"Media Foundation playback error");
      if (ready()) return true;
      Sleep(10);
    } while (GetTickCount64()<end);
    return false;
  };
  check(wait([&]{return stream.positionMs()>100;}),"stream clock");
  check(stream.durationMs()==2000,"stream duration");
  stream.setPaused(true);
  check(wait([&]{return stream.paused();}),"pause");
  auto pausedMs=stream.playedMs();
  Sleep(200);
  check(pausedMs>0 && stream.playedMs()==pausedMs,"paused stream clock");
  stream.setPaused(false);
  check(wait([&]{return stream.positionMs()>350;}),"resume");
  stream.seekFraction(.65);
  check(wait([&]{stream.playedMs();return stream.ended();}),"stream seek and finish");
  check(stream.playedMs()>700 && stream.playedMs()<1550,"stream listening time excludes seek");
  stream.stop();
  check(!stream.active(),"stream shutdown");
  std::cout<<"Loopback streaming, clock, pause, resume and end passed\n";
}
int main(int argc,char** argv) try {
  if (argc==3 && std::string(argv[1])=="--stream-check") {
    verifyStream(std::stoi(argv[2]));
    return 0;
  }
  if (argc>1 && std::string(argv[1])=="--lists") {
    auto fetch=[](const Request& req){return request(req);};
    auto lists=search("wy-lists","钢琴",1,fetch);
    check(!lists.empty(),"playlist search empty");
    std::cout<<"public playlists: "<<lists.size()<<std::endl;
    const auto* longest=&lists.front();
    for (auto& item:lists)
      if (std::stoi(item.duration)>std::stoi(longest->duration)) longest=&item;
    auto id=longest->songId.substr(5);
    std::cout<<"list track count: "<<std::stoi(longest->duration)<<std::endl;
    for (auto p:{1,2}) {
      auto tracks=search("wy-list",id,p,fetch);
      std::cout<<"page "<<p<<" metadata rows: "<<tracks.size()<<std::endl;
      if (p==1 || std::stoi(longest->duration)>30) check(!tracks.empty() && tracks.front().source=="wy","empty playlist or wrong type");
    }
    return 0;
  }
  if (argc>1 && std::string(argv[1])=="--catalog") {
    int valid=0;
    lx::storage::PlaylistStore library(":memory:");
    for (auto& [source,body]:samples) try {
      auto rows=search(source,"钢琴",1,[](const Request& r){return request(r);});
      int tagged=0;
      for (const auto& row:rows) {
        if (!row.artist.empty() && !row.duration.empty()) ++tagged;
        check(library.saveOnline(library.active(),row.onlineJson),"save catalog result");
      }
      std::cout<<source<<" metadata count "<<rows.size()<<", artist and duration "<<tagged<<std::endl;
      if (!rows.empty()) ++valid;
    } catch (const std::exception& e) {std::cout<<source<<" "<<e.what()<<std::endl;}
    auto tracks=library.tracks(library.active());
    for (auto& track:tracks) check(!library.onlineMetadata(track.id).empty(),"read saved metadata");
    std::cout<<"Reopened "<<tracks.size()<<" live results in memory\n";
    return valid>=2 ? 0 : 1;
  }
  if (argc>1 && std::string(argv[1])=="--offline-resolve") {
    int failed=0;
    for (int i=2;i<argc;++i) {
      std::ifstream f(argv[i],std::ios::binary);
      Script script{argv[i],std::string((std::istreambuf_iterator<char>(f)),{})};
      auto platforms=inspect(script);
      for (auto& [id,body]:samples) {
        if (platforms.find(id)==std::string::npos) continue;
        auto row=search(id,"测试",1,[&](const auto&){return Response{200,body,{}};}).at(0);
        std::atomic<int> requests=0;
        std::cout<<argv[i]<<" "<<id<<" ";
        try {
          auto resolved=resolve(script,row.onlineJson,"auto",[&](const Request& req){
            ++requests;
            validateUrl(req.url);
            if (fs::path(script.name).filename()=="test_source.js")
              return Response{200,R"({"code":0,"msg":"mock","url":"https://example.org/silence.wav","data":"https://example.org/silence.wav"})","Content-Type: application/json\r\n"};
            return Response{200,R"({"code":200,"msg":"mock","status":200,"url":"https://example.org/silence.wav","data":{"url":"https://example.org/silence.wav","token":"fixture","accessToken":"fixture"}})","Content-Type: application/json\r\n"};
          });
          check(resolved.url=="https://example.org/silence.wav","not a fixture URL");
          if (id=="wy") {
            std::string failure;
            try {
              resolve(script,row.onlineJson,"auto",[](const Request&){
                return Response{200,R"({"code":1405,"msg":"非法appId参数","message":"非法appId参数","token":"sensitive_fixture"})",{}};
              });
            } catch (const std::exception& e) {failure=e.what();}
            check(!failure.empty() && failure!="Error" && failure.find("sensitive_fixture")==std::string::npos,
                  "missing or unsafe diagnostic");
            if (fs::path(script.name).filename()=="lx-music-source.js")
              check(failure.find("1405")!=std::string::npos && failure.find("appId")!=std::string::npos,
                    "anonymous login diagnostic");
            std::cout<<"failure diagnostic ok, ";
          }
          std::cout<<resolved.quality<<" ok";
        } catch (const std::exception& e) {
          ++failed;
          std::cout<<"offline failure: "<<e.what();
        }
        std::cout<<" ("<<requests<<" mock requests)"<<std::endl;
      }
    }
    return failed ? 1 : 0;
  }
  if (argc>1 && std::string(argv[1])=="--offline-inspect") {
    for (int i=2;i<argc;++i) {
      std::ifstream f(argv[i],std::ios::binary);
      std::string code((std::istreambuf_iterator<char>(f)),{});
      try { auto capabilities=inspect({argv[i],code});std::cout<<argv[i]<<": "<<capabilities<<"\n"; }
      catch (const std::exception& e) {std::cout<<argv[i]<<" offline: "<<e.what()<<"\n";return 1;}
    }
    return 0;
  }
  verifyLxApi();
  check(lx::core::durationMismatch("00:11",24) && lx::core::durationMismatch("03:10",30) &&
        !lx::core::durationMismatch("00:15",16) && !lx::core::durationMismatch("",24) &&
        !lx::core::durationMismatch("04:01",0),"detect unexpected streams");
  verifySession();
  verifySupersededSearch();
  auto lists=search("wy-lists","sample",1,[](const Request& r) {
    check(r.url.find("type=1000")!=std::string::npos,"playlist URL");
    return Response{200,R"({"result":{"playlists":[{"id":42,"name":"list","creator":{"nickname":"作者"},"trackCount":2}]}})",{}};
  });
  check(lists.size()==1 && lists.front().songId=="list_42" && lists.front().artist=="作者","public list mapping");
  auto detail=search("wy-list","42",1,[](const Request& r) {
    if (r.url.find("/playlist/detail")!=std::string::npos)
      return Response{200,R"({"playlist":{"trackIds":[{"id":2},{"id":1}],"tracks":[]}})",{}};
    return Response{200,R"({"songs":[{"id":1,"name":"A"},{"id":2,"name":"B","dt":120000}]})",{}};
  });
  check(detail.size()==2 && detail.front().source=="wy" && detail.front().title=="B" &&
        detail.front().songId=="wy_2" && detail.front().duration=="02:00","song metadata and playlist order");
  auto combined=searchPage("all","测试",1,[](const Request& r) {
    if (r.url.find("163.com")!=std::string::npos)
      return Response{200,R"({"result":{"songs":[{"id":1,"name":"A"},{"id":2,"name":"B"}]}})",{}};
    if (r.url.find("kuwo.cn")!=std::string::npos) return Response{200,samples.at("kw"),{}};
    return Response{503,"",{}};
  });
  check(combined.tracks.size()==3 && combined.tracks[0].title=="A" &&
        combined.tracks[1].source=="kw" && combined.tracks[2].title=="B" &&
        combined.unavailable==std::vector<std::string>{"kg"},"combined results with a failed catalog");
  reject([&]{searchPage("all","测试",1,[](const Request&){return Response{503,"",{}};});});
  lx::storage::PlaylistStore db(":memory:");
  auto list=db.active();
  for (const auto& [platform,body]:samples) {
    auto results=search(platform,"测试 &",2,[&](const Request& r){
      check(r.url.starts_with("https://"),"catalog URL");
      check(platform=="tx" || r.url.find("%E6%B5%8B%E8%AF%95%20%26")!=std::string::npos,"UTF-8 query");
      return Response{200,body,{}};
    });
    check(results.size()==1,"search result count "+platform);
    auto& t=results.front();
    check(t.title=="测试" && t.artist=="Artist" && t.duration=="02:03" &&
          t.album=="A" && t.source==platform,"metadata mapping "+platform);
    check(db.saveOnline(list,t.onlineJson) && !db.saveOnline(list,t.onlineJson),"dedupe "+platform);
  }
  check(db.tracks(list).size()==5,"save across platforms");
  auto first=db.tracks(list).front();
  auto raw=db.onlineMetadata(first.id);
  Script script{"test.js",R"js(
    const { on, send, EVENT_NAMES, request, utils }=lx;
    on(EVENT_NAMES.request,async ({action,source,info})=>{
      if (action!=='musicUrl'||source!=='kg'||info.musicInfo.hash!=='abcd'||!info.musicInfo.songmid)
        throw Error('bad LX info')
      const token=utils.buffer.bufToString(utils.buffer.from('测试'),'base64')
      if (token!=='5rWL6K+V') throw Error('bad buffer')
      return new Promise((resolve,reject)=>request('https://example.com/link',
        {method:'POST',body:{type:info.type}},(err,resp)=>err?reject(err):resolve(resp.body.url)))
    })
    send(EVENT_NAMES.inited,{sources:{kg:{type:'music',actions:['musicUrl'],qualitys:['128k']}}})
  )js"};
  check(inspect(script)=="kg","LX source init");
  db.setOption("online.script."+script.name,script.code);
  db.setOption("online.name",script.name);
  check(db.sourceNames()==std::vector<std::string>{script.name},"stored script");
  db.setOption("online.script.A.js","a");
  db.setOption("online.script.乙.js","b");
  check(db.sourceNames().front()==script.name,"old preferred source remains first");
  std::vector<std::string> priority{"乙.js",script.name,"A.js"};
  db.setSourceOrder(priority);
  check(db.option("online.name")==priority.front() && db.sourceNames()==priority,"priority order");
  reject([&]{db.setSourceOrder({"A.js","A.js",script.name});});
  db.removeSource("乙.js");
  check(db.option("online.name")==script.name,"removing primary promotes backup");
  db.setOption("online.name","");
  db.setSourceOrder({"A.js",script.name});
  check(db.option("online.name").empty(),"reorder does not enable disabled sources");
  db.removeSource("A.js");
  db.removeSource(script.name);
  check(db.option("online.name").empty() && db.sourceNames().empty(),"removed script");
  auto result=resolve(script,raw,"auto",[](const auto& req){
    check(req.method=="POST" && req.body==R"({"type":"128k"})","request options");
    return Response{200,R"({"url":"https://example.org/sample"})",{}};
  });
  check(result.quality=="128k" && result.url=="https://example.org/sample","source resolution");
  reject([&]{resolve(script,raw,"flac",{});});
  reject([&]{validateUrl("file:///private");});
  reject([&]{validateUrl("http://localhost/");});
  reject([&]{inspect({"bad.js","throw Error('bad')"});});
  reject([&]{search("tx","test",1,[](const Request&){return Response{200,R"({"req":{"code":2001}})",{}};});});
  reject([&]{search("mg","test",1,[](const Request&){return Response{200,R"({"code":411})",{}};});});
  reject([&]{search("wy","test",1,[](const Request&){return Response{503,"",{}};});});
  auto dir=fs::temp_directory_path()/("lx-online-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  check(fs::create_directory(dir),"fixture directory");
  auto save=[&](const Transfer& transfer){return download(result.url,dir,L"测试 / 1",transfer);};
  auto write=[](const auto&,const Sink& sink){sink("RIFF",4);sink("0000WAVEdata",12);};
  auto a=save(write),b=save(write);
  check(a!=b && a.parent_path()==dir && fs::file_size(a)==16 && a.extension()==".wav","download");
  reject([&]{save([](const auto&,const Sink& sink){sink("<html>",6);});});
  reject([&]{save([](const auto&,const Sink& sink){sink("ID3",3);throw std::runtime_error("transfer failed");});});
  std::stop_source canceled;
  reject([&]{download(result.url,dir,L"cancel",[&](const auto& u,const Sink& sink) {
    write(u,sink);
    canceled.request_stop();
  },canceled.get_token());});
  reject([&]{download(result.url,dir,L"failed-tag",write,{},false,
      [](const auto&){throw std::runtime_error("tag save failed");});});
  std::stop_source late;
  reject([&]{download(result.url,dir,L"late-cancel",write,late.get_token(),false,
      [&](const auto&){late.request_stop();});});
  for (auto& file:fs::directory_iterator(dir))
    check(file.path()==a || file.path()==b,"failed or canceled download left staged data");
  db.exportFile(dir/"online.json",list);
  lx::storage::PlaylistStore copy(":memory:",false);
  auto saved=copy.tracks(copy.importFile(dir/"online.json"));
  check(saved.size()==5 && copy.onlineMetadata(saved.front().id).find("abcd")!=std::string::npos,
        "online export and re-import");
  auto restored=resolve(script,copy.onlineMetadata(saved.front().id),"auto",[](const Request&){
    return Response{200,R"({"url":"https://example.org/new"})",{}};
  });
  check(restored.url=="https://example.org/new","restore should resolve a fresh address");
  for (auto& file:fs::directory_iterator(dir)) check(file.path().extension()!=".part","stale partial file");
  fs::remove_all(dir);
  std::cout<<"Five mock catalogs, user API, playlist persistence and downloads passed\n";
  return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
