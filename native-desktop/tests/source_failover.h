#pragma once
#include "tone_probe.h"

namespace replay {
std::string base;
std::atomic_int requests{};
online::Response fixture(const std::string& name,const online::Request&,std::stop_token) {
  // Use the unmodified scripts, substituting HTTP responses, never their JS callbacks.
  const std::string headers="Content-Type: application/json\r\n";
  if (name=="lx-music-source.js")
    return {200,R"({"code":1405,"msg":"fixture appId denied","message":"fixture appId denied"})",headers};
  if (name=="test_source.js") {
    auto url=base+"/missing";
    return {200,"{\"code\":0,\"msg\":\"mock\",\"url\":\""+url+"\",\"data\":\""+url+"\"}",headers};
  }
  ++requests;
  auto url=base+"/sample.wav";
  return {200,"{\"code\":200,\"status\":200,\"url\":\""+url+"\",\"data\":{\"url\":\""+url+
              "\",\"token\":\"fixture\",\"accessToken\":\"fixture\"}}",headers};
}
void checkFixture(const online::Resolved& result) {
  require(result.url==base+"/missing" || result.url==base+"/sample.wav","unexpected test endpoint");
}
online::Response live(const std::string&,const online::Request& request,std::stop_token stop) {
  if (stop.stop_requested()) throw std::runtime_error("cancelled");
  return tone_probe::live(request,stop);
}
void checkSignal(const online::Resolved& result) {
  online::validateStream(result.url);
  require(tone_probe::checkLength(result.url,result.quality=="320k"?282428:178690),"test signal size");
  tone_probe::checkTone(result.url,1000);
}
}

static void testSourceFailover(bool live,int port,int repeats) {
  require(repeats>=1 && repeats<=50,"invalid repeat count");
  auto h=prepareSoak();
  std::vector<std::string> order{"test_source.js","test_source1.js"};
  Track track;
  if (live) {
    auto results=tone_probe::catalog("kg");
    auto it=std::find_if(results.begin(),results.end(),[](const auto& t) {
      return t.title=="1000 Hz" && t.artist=="Qitup" && t.album=="Audio Tools" && t.duration=="00:11";
    });
    require(it!=results.end(),"1000 Hz test signal missing");
    track=*it;
    playbackTransport={replay::live,replay::checkSignal};
  } else {
    require(port>0 && port<65536,"invalid replay port");
    replay::base="http://127.0.0.1:"+std::to_string(port);
    order.insert(order.begin(),"lx-music-source.js");
    track={"search:wy_7","fixture","","","","","wy_7","wy",
           R"({"id":"wy_7","source":"wy","name":"fixture","singer":"fixture","meta":{"songId":7}})"};
    playbackTransport={replay::fixture,replay::checkFixture};
  }
  for (auto& name:order) library->setOption("online.script."+name,tone_probe::script(name).code);
  library->setSourceOrder(order,true);
  playMode=PlayMode::None;
  auto began=GetTickCount64();
  playTrack(track,"@search");
  showDetails(true);
  require(SetTimer(mainWindow,1,200,nullptr)!=0,"timer");
  ULONGLONG frame=0;
  auto pumpStream=[&] {
    pumpSoak();
    require(current && !lastFailure && details && IsWindowVisible(h),"source chain exhausted");
    if (!stream.active() || stream.opening() || jobs.busy(Task::Lyrics)) return;
    if (g_lyrics.empty()) {
      for (int i=0;i<16;++i)
        g_lyrics.push_back({double(i),L"音频测试 "+std::to_wstring(i),L"Playback test",{},{}});
    }
    if (GetTickCount64()>=frame) {
      renderSoak(mainWindow);
      renderSoak(h);
      require(!detail.rows.empty(),"no lyrics rendered during streaming");
      frame=GetTickCount64()+200;
    }
  };
  size_t last=0;
  while (GetTickCount64()-began<110000) {
    pumpStream();
    if (last!=sourcePlan.next) {
      last=sourcePlan.next;
      std::cout<<"attempt "<<last<<" at "<<GetTickCount64()-began<<" ms"<<std::endl;
    }
    if (stream.active() && !stream.opening() && stream.positionMs()>2500 && stream.playedMs()>1500) break;
  }
  require(stream.active() && !stream.failed() && stream.playedMs()>1500 &&
          !detail.rows.empty() && detailLine>0,"no sustained playback with lyric sync");
  if (!live) require(sourcePlan.next==3 && sourcePlan.errors.find(L"1405")!=std::wstring::npos &&
                     sourcePlan.errors.find(L"Windows")!=std::wstring::npos,"expected rejected API then 404 stream");
  std::cout<<"playing via source "<<sourcePlan.next<<" position="<<stream.positionMs()
           <<" played="<<stream.playedMs()<<" duration="<<stream.durationMs()<<std::endl;
  sampleSoak(GetTickCount64()-began,1,int(sourcePlan.next)-1,1);
  for (int i=1;!live && i<=repeats;++i) {
    auto calls=replay::requests.load();
    auto again=GetTickCount64();
    playTrack(track,"@search");
    require(sourcePlan.next==1,"repeat must start with highest priority");
    while (GetTickCount64()-again<40000) {
      pumpStream();
      if (stream.active() && stream.playedMs()>1600) break;
    }
    std::cout<<"repeat: "<<GetTickCount64()-again<<" ms, extra successful source requests: "
             <<replay::requests.load()-calls<<std::endl;
    require(sourcePlan.next==3 && stream.playedMs()>1600,"repeat playback after fallback");
    require(replay::requests.load()==calls,"replay lost fallback session cache");
    if (i%5==0) sampleSoak(GetTickCount64()-began,i+1,2*(i+1),i+1);
  }
  if (!live) {
    resetPlayer();
    require(!activeSource && !sourcePlan.previous,"stopped player retains source session");
  }
  KillTimer(mainWindow,1);
}
