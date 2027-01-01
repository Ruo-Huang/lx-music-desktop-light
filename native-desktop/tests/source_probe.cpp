#include "tone_probe.h"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <regex>
using namespace lx::online;
using namespace tone_probe;
namespace {
int testTone(const std::string& id,const std::string& only={},bool repeat=false,bool headOnly=false,bool bass=false,bool delayedCheck=false){
  auto tracks=catalog(id);
  auto tone=std::find_if(tracks.begin(),tracks.end(),[bass](const auto& t){
    if(bass) return t.title=="60Hz Sine Wave" && t.artist=="Bass Mekanik" && t.duration=="00:15";
    return t.title=="1000 Hz" && t.artist=="Qitup" && t.album=="Audio Tools" && t.duration=="00:11";
  });
  if(tone==tracks.end()) throw std::runtime_error("test signal not found");
  log(id+" / "+tone->title+" / "+tone->duration);
  if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) throw std::runtime_error("COM");
  struct Com {~Com(){CoUninitialize();}} com;
  int failures=0;
  for(auto name:{"test_source.js","test_source1.js"}) try{
    if(!only.empty() && only!=name) continue;
    auto source=script(name);
    log(source.name+" "+inspect(source));
    SourceSession session(std::move(source));
    for (int i=0;i<(repeat ? 2 : 1);++i) {
      log("resolution "+std::to_string(i+1));
      auto fetch=[&](const auto& request){
        if(id=="kg" && request.url.find("/lx/api/?")!=std::string::npos){
          const std::regex field("[?&](songmid|mainHash|hash|albumId)=([A-Za-z0-9]+)");
          int matched=0;
          for(std::sregex_iterator p(request.url.begin(),request.url.end(),field),end;p!=end;++p){
            if(tone->onlineJson.find(p->str(2))==std::string::npos) throw std::runtime_error("unexpected metadata");
            ++matched;
          }
          log("matched catalog fields "+std::to_string(matched));
        }
        return live(request);
      };
      auto result=delayedCheck ? session.resolvePlayback(tone->onlineJson,"auto",fetch,{},[](int seconds){
        if(seconds%15==0) log("HTTP 429 cooldown: "+std::to_string(seconds)+"s");
      }) : session.resolve(tone->onlineJson,"auto",fetch);
      log(std::string(result.cached?"cache hit ":"resolved ")+result.quality+" via "+origin(result.url));
      if(i && !result.cached) throw std::runtime_error("replay missed session cache");
      if(!i && id=="kg" && !checkLength(result.url,bass ? (result.quality=="320k"?622985:241402) :
                                   (result.quality=="320k"?282428:178690)))
        throw std::runtime_error("stream length does not match catalog; not played");
      if(headOnly) continue;
      if(!i) checkTone(result.url,bass?60:1000);
      play(result.url,repeat && i==0);
    }
    log("PASS");
  }catch(const std::exception& e){
    ++failures;
    std::string msg=e.what();
    if(msg.find("://")!=std::string::npos || msg.find('<')!=std::string::npos) msg="invalid response (redacted)";
    log("FAIL "+msg);
  }
  return failures ? 1 : 0;
}
}
int main(int argc,char** argv) try {
  if(argc!=2) return 2;
  std::string mode=argv[1];
  if(mode=="--tone-kg") return testTone("kg");
  if(mode=="--tone-tx") return testTone("tx");
  if(mode=="--flower-tx") return testTone("tx","test_source.js");
  if(mode=="--star-repeat") return testTone("kg","test_source1.js",true);
  if(mode=="--star-head") return testTone("kg","test_source1.js",false,true);
  if(mode=="--star-bass") return testTone("kg","test_source1.js",true,false,true);
  if(mode=="--star-delayed-check") return testTone("kg","test_source1.js",true,false,true,true);
  if(mode=="--preview"){
    for(auto name:{"test_source.js","test_source1.js"}) inspectCalls(script(name));
    return 0;
  }
  if(mode=="--catalog"){
    for(auto id:{"kg","kw","wy","tx"}) try{
      auto tracks=catalog(id);
      for(size_t i=0;i<tracks.size() && i<6;++i){
        const auto& t=tracks[i];
        log(t.songId+" "+t.title+" / "+t.artist+" / "+t.album+" "+t.duration);
      }
    }catch(const std::exception& e){log(e.what());}
    return 0;
  }
  return 2;
}catch(const std::exception& e){log(e.what());return 1;}
