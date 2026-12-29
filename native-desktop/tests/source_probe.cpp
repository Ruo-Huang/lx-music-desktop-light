// Opt-in diagnostics. Do not print request headers, query strings, tokens, or stream URLs.
#include "online/service.h"
#include "audio/stream_player.h"
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <cmath>
#include <memory>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <regex>
#include <stdexcept>
#include <string>
using namespace lx::online;
using namespace std::chrono;
namespace {
constexpr auto query="1000Hz 正弦波";
std::mutex logMutex;
void log(const std::string& s){
  std::lock_guard lock(logMutex);
  std::cout<<s<<std::endl;
}
std::string origin(const std::string& url){
  validateUrl(url);
  return url.substr(0,url.find_first_of("/?#",url.find("://")+3));
}
Script script(const std::string& name){
  std::ifstream in("dist/"+name,std::ios::binary);
  if(!in) throw std::runtime_error("missing script");
  return {name,std::string(std::istreambuf_iterator<char>(in),{})};
}
void inspectCalls(const Script& s){
  log(s.name+" registered "+inspect(s));
  for(std::string id:{"kg","kw","wy"}){
    auto meta=R"({"id":"fixture","source":")"+id+R"(","name":"test","singer":"test","interval":"00:10","meta":{"songId":1,"albumId":"1","albumName":"test","hash":"fixture","qualitys":[],"_qualitys":{}}})";
    try{
      resolve(s,meta,"auto",[&](const Request& r){
        auto host=origin(r.url);
        auto path=r.url.substr(host.size());
        path.resize(std::min(path.size(),path.find('?')));
        if(path.size()>44) path="/...";
        log(id+" "+r.method+" "+host+path+" size="+std::to_string(r.body.size()));
        throw std::runtime_error("preview only");
        return Response{};
      });
    }catch(const std::exception&) {}
  }
}
std::vector<lx::core::Track> catalog(const std::string& id){
  return search(id,query,1,[](const Request& r){return request(r);});
}
std::wstring streamUrl(const std::string& url){
  validateStream(url);
  auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url.c_str(),-1,nullptr,0);
  if(!n) throw std::runtime_error("invalid URL encoding");
  std::wstring wide(n,0);
  MultiByteToWideChar(CP_UTF8,0,url.c_str(),-1,wide.data(),n);
  return wide;
}
struct Release {void operator()(IUnknown* p)const{p->Release();}};
void require(HRESULT hr){if(FAILED(hr)) throw std::runtime_error("Media Foundation decode failed");}
// Check a two-second PCM window against the exact test frequency. Never write audio to disk.
void checkTone(const std::string& url,int hz){
  require(MFStartup(MF_VERSION));
  struct Cleanup {~Cleanup(){MFShutdown();}} cleanup;
  IMFSourceReader* raw=nullptr;
  require(MFCreateSourceReaderFromURL(streamUrl(url).c_str(),nullptr,&raw));
  std::unique_ptr<IMFSourceReader,Release> reader(raw);
  IMFMediaType* media=nullptr;
  require(MFCreateMediaType(&media));
  std::unique_ptr<IMFMediaType,Release> type(media);
  require(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio));
  require(type->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_Float));
  constexpr DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
  require(reader->SetCurrentMediaType(stream,nullptr,type.get()));
  require(reader->GetCurrentMediaType(stream,&media));
  type.reset(media);
  UINT32 channels=0,rate=0;
  require(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels));
  require(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate));
  if(!channels||channels>8||rate<8000||rate>192000) throw std::runtime_error("unexpected PCM format");
  double re=0,im=0,power=0;
  unsigned frames=0;
  for(int blocks=0;blocks<1000 && frames<3*rate;++blocks){
    DWORD flags=0;
    IMFSample* sample=nullptr;
    require(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample));
    std::unique_ptr<IMFSample,Release> owned(sample);
    if(flags&MF_SOURCE_READERF_ENDOFSTREAM) break;
    if(!sample) continue;
    IMFMediaBuffer* data=nullptr;
    require(sample->ConvertToContiguousBuffer(&data));
    std::unique_ptr<IMFMediaBuffer,Release> buffer(data);
    BYTE* ptr=nullptr;
    DWORD length=0;
    require(buffer->Lock(&ptr,nullptr,&length));
    for(size_t i=0;i<length/sizeof(float)&&frames<3*rate;i+=channels,++frames){
      if(frames<rate) continue;
      double sampleValue=reinterpret_cast<const float*>(ptr)[i];
      double angle=6.283185307179586*hz*frames/rate;
      re+=sampleValue*std::cos(angle);
      im+=sampleValue*std::sin(angle);
      power+=sampleValue*sampleValue;
    }
    require(buffer->Unlock());
  }
  double fraction=power>0?(re*re+im*im)/(rate*power):0;
  log(std::to_string(hz)+" Hz power fraction "+std::to_string(fraction));
  if(frames<3*rate||!(fraction>0.80)) throw std::runtime_error("test tone not verified");
}
void play(const std::string& url,bool full){
  auto wide=streamUrl(url);
  lx::audio::StreamPlayer player;
  if(!player.start(wide,0)) throw std::runtime_error("stream startup failed");
  auto end=steady_clock::now()+seconds(35);
  unsigned last=0;
  auto started=steady_clock::time_point{};
  while(steady_clock::now()<end){
    MSG msg{};
    while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(player.failed()) throw std::runtime_error("Media Foundation failure");
    if(!player.opening()){
      if(started==steady_clock::time_point{}) started=steady_clock::now();
      auto ms=player.positionMs();
      if(ms>=last+(full ? 2500 : 500)){
        last=ms;
        log("playback "+std::to_string(ms)+" / "+std::to_string(player.durationMs())+" ms");
      }
      if(!full && ms>2000) return;
      if(player.ended()){
        auto elapsed=duration_cast<milliseconds>(steady_clock::now()-started).count();
        log("natural end after "+std::to_string(elapsed)+"ms");
        if(elapsed>2000) return;
        break;
      }
    }
    Sleep(15);
  }
  throw std::runtime_error("no sustained playback");
}
Response live(const Request& r){
  static const std::set<std::string> allowed={
    "https://registry.npmjs.org","https://registry.npmmirror.com","http://97.64.37.235",
    "https://yy.kxwa.top","https://music-api.gdstudio.xyz","https://api.chksz.com"
  };
  auto host=origin(r.url);
  if(!allowed.contains(host)||r.method!="GET"||!r.body.empty()){
    log("unexpected script destination blocked: "+host);
    throw std::runtime_error("unexpected script destination");
  }
  auto path=r.url.substr(host.size());
  path=path.substr(0,path.find('?'));
  auto tag=host+(path.starts_with("/flower/") ? "/flower/..." : path);
  auto start=steady_clock::now();
  try{
    auto response=request(r);
    auto ms=duration_cast<milliseconds>(steady_clock::now()-start).count();
    auto& body=response.body;
    if (path=="/lx/api/" && response.status==200) {
      const std::regex keys("\"(source|quality|br|format|quality_fallback|encrypted)\"\\s*:\\s*\"?([a-zA-Z0-9_]{1,12})");
      for (std::sregex_iterator it(body.begin(),body.end(),keys),end;it!=end;++it)
        log("response "+it->str(1)+"="+it->str(2));
    }
    auto type=body.starts_with("{") ? "object" : body.starts_with("<") ? "markup" : "other";
    log(tag+" HTTP "+std::to_string(response.status)+" "+type+" "+std::to_string(body.size())+" bytes "+std::to_string(ms)+"ms");
    if(response.status>=400) {
      std::smatch found;
      if(std::regex_search(response.headers,found,std::regex("retry-after: *([0-9]+)",std::regex::icase)))
        log("Retry-After "+found.str(1));
      if(std::regex_search(body,found,std::regex("\"(message|msg)\"\\s*:\\s*\"([^\"\\r\\n]{1,100})\"")) &&
         found.str(2).find("://")==std::string::npos && !std::regex_search(found.str(2),std::regex("[A-Za-z0-9]{10}|[0-9]{1,3}\\.[0-9]")))
        log("service message: "+found.str(2));
    }
    return response;
  }catch(const std::exception& e){log(tag+" transport: "+e.what());throw;}
}
bool checkLength(const std::string& url,unsigned expected) {
  auto response=request({url,"HEAD","","",8000});
  std::smatch length;
  if (std::regex_search(response.headers,length,std::regex("content-length: *([0-9]+)",std::regex::icase))) {
    log("CDN HEAD HTTP "+std::to_string(response.status)+" bytes "+length.str(1)+" expected "+std::to_string(expected));
    return response.status==200 && std::abs(std::stod(length.str(1))/expected-1)<0.05;
  }
  log("CDN HEAD HTTP "+std::to_string(response.status)+" no Content-Length");
  return false;
}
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
