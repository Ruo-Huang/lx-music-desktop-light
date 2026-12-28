#include "wav_player.h"
#include "media_decoder.h"
#include <fstream>
#include <cstring>
#include <algorithm>
#ifdef _WIN32
#include <windows.h>
#endif
namespace lx::audio {
namespace {
PcmBuffer convertToDevice(const PcmBuffer& src,std::uint32_t rate,std::uint16_t channels,std::uint16_t bits){
  PcmBuffer out; out.sampleRate=rate; out.channels=channels; out.bitsPerSample=bits; if(src.bitsPerSample!=16||bits!=32)return src;
  const std::uint32_t srcFrames=src.frameCount; out.frameCount=static_cast<std::uint32_t>((static_cast<std::uint64_t>(srcFrames)*rate+src.sampleRate/2)/src.sampleRate); out.bytes.resize(static_cast<std::size_t>(out.frameCount)*channels*4);
  for(std::uint32_t i=0;i<out.frameCount;++i){double at=static_cast<double>(i)*src.sampleRate/rate;std::uint32_t si=std::min<std::uint32_t>(static_cast<std::uint32_t>(at),srcFrames-1);const auto* in=reinterpret_cast<const std::int16_t*>(src.bytes.data())+si*src.channels;float left=in[0]/32768.0f;float right=src.channels>1?in[1]/32768.0f:left;auto* dst=reinterpret_cast<float*>(out.bytes.data())+static_cast<std::size_t>(i)*channels;for(std::uint16_t c=0;c<channels;++c)dst[c]=(c&1)?right:left;}
  return out;
}
}
WavPlayer::~WavPlayer(){stop();}
bool WavPlayer::start(const std::filesystem::path& path,std::string* error,const std::filesystem::path& logPath){
  stop(); paused_=false; positionFrames_=0; logPath_=logPath; PcmBuffer b;
  auto ext=path.extension().string(); std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));}); bool decoded=(ext==".wav")?WavDecoder::decode(path,b,error):MediaDecoder::decode(path,b,error); if(!decoded){log("decode failed");return false;}
  log("decoded WAV frames="+std::to_string(b.frameCount));
  if(!output_.initialize(b.sampleRate,b.channels,b.bitsPerSample)){if(error)*error="WASAPI initialization failed";log("WASAPI initialization failed hr=0x"+std::to_string(output_.errorCode()));return false;}
  log("WASAPI started format="+std::to_string(output_.sampleRate())+"/"+std::to_string(output_.channels())+"/"+std::to_string(output_.bitsPerSample())); b=convertToDevice(b,output_.sampleRate(),output_.channels(),output_.bitsPerSample()); log("converted frames="+std::to_string(b.frameCount)); totalFrames_=b.frameCount; running_=true; thread_=std::thread(&WavPlayer::run,this,std::move(b)); return true;
}
void WavPlayer::run(PcmBuffer b){const std::uint32_t frameBytes=b.channels*(b.bitsPerSample/8);std::uint32_t pos=0;while(running_&&pos<b.frameCount){if(paused_){Sleep(20);continue;}std::uint32_t n=std::min<std::uint32_t>(1024,b.frameCount-pos);std::uint32_t written=output_.write(b.bytes.data()+static_cast<std::size_t>(pos)*frameBytes,n,frameBytes);if(!written){Sleep(2);continue;}pos+=written; positionFrames_=pos;
}output_.stop();log("playback finished");running_=false;}
void WavPlayer::log(const std::string& message){if(logPath_.empty())return;std::ofstream f(logPath_,std::ios::app);if(f)f<<message<<'\n';}
void WavPlayer::stop(){running_=false;if(thread_.joinable())thread_.join();output_.stop();}
}






