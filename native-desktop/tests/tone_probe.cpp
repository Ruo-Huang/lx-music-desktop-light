#include "tone_probe.h"
// Opt-in diagnostics. Do not print request headers, query strings, tokens, or stream URLs.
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
namespace tone_probe {
using namespace lx::online;
using namespace std::chrono;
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
Response live(const Request& r,std::stop_token stop){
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
    auto response=request(r,stop);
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
}
