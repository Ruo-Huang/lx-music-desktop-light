#include "wav_player.h"
#include "media_decoder.h"
#include <fstream>
#include <algorithm>
#include <cctype>
#ifdef _WIN32
#include <windows.h>
#include <objbase.h>
#endif
namespace lx::audio {
namespace { PcmBuffer convertToDevice(const PcmBuffer& src,std::uint32_t rate,std::uint16_t channels,std::uint16_t bits){PcmBuffer out;out.sampleRate=rate;out.channels=channels;out.bitsPerSample=bits;if((src.bitsPerSample!=16&&src.bitsPerSample!=32)||bits!=32)return src;const auto frames=src.frameCount;out.frameCount=static_cast<std::uint32_t>((static_cast<std::uint64_t>(frames)*rate+src.sampleRate/2)/src.sampleRate);out.bytes.resize(static_cast<std::size_t>(out.frameCount)*channels*4);for(std::uint32_t i=0;i<out.frameCount;++i){auto si=std::min<std::uint32_t>(static_cast<std::uint32_t>(static_cast<double>(i)*src.sampleRate/rate),frames-1);float l=0.0f,r=0.0f;if(src.bitsPerSample==16){const auto* in=reinterpret_cast<const std::int16_t*>(src.bytes.data())+si*src.channels;l=in[0]/32768.0f;r=src.channels>1?in[1]/32768.0f:l;}else{const auto* in=reinterpret_cast<const float*>(src.bytes.data())+si*src.channels;l=in[0];r=src.channels>1?in[1]:l;}auto* dst=reinterpret_cast<float*>(out.bytes.data())+static_cast<std::size_t>(i)*channels;for(std::uint16_t c=0;c<channels;++c)dst[c]=(c&1)?r:l;}return out;} }
WavPlayer::~WavPlayer(){stop();}
bool WavPlayer::start(const std::filesystem::path& path,std::string* error,const std::filesystem::path& logPath){stop();paused_=false;positionFrames_=0;seekFrame_=UINT32_MAX;logPath_=logPath;PcmBuffer b;auto ext=path.extension().string();std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});bool ok=(ext==".wav")?WavDecoder::decode(path,b,error):MediaDecoder::decode(path,b,error);if(!ok){log("decode failed");return false;}log("decoded frames="+std::to_string(b.frameCount));if(!output_.initialize(b.sampleRate,b.channels,b.bitsPerSample)){if(error)*error="WASAPI initialization failed";log("WASAPI initialization failed");return false;}log("WASAPI started format="+std::to_string(output_.sampleRate())+"/"+std::to_string(output_.channels())+"/"+std::to_string(output_.bitsPerSample()));b=convertToDevice(b,output_.sampleRate(),output_.channels(),output_.bitsPerSample());sampleRate_=output_.sampleRate(); totalFrames_=b.frameCount;log("converted frames="+std::to_string(b.frameCount));running_=true;thread_=std::thread(&WavPlayer::run,this,std::move(b));return true;}
void WavPlayer::setVolume(float volume){output_.setVolume(volume);}
void WavPlayer::seekFraction(double fraction){if(fraction<0)fraction=0;if(fraction>1)fraction=1;seekFrame_=static_cast<std::uint32_t>(fraction*totalFrames_);}
void WavPlayer::run(PcmBuffer b) {
  const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  const auto frameBytes=b.channels*(b.bitsPerSample/8);
  std::uint32_t pos=0;
  while (running_) {
    auto requested=seekFrame_.exchange(UINT32_MAX);
    if (requested!=UINT32_MAX) {
      output_.reset();
      pos=std::min(requested,b.frameCount);
    }
    // The UI advances the queue at totalFrames. Wait for the tail in WASAPI to play first.
    auto queued=std::min(pos,output_.queuedFrames());
    positionFrames_=pos-queued;
    if (pos==b.frameCount && queued==0) break;
    if (paused_ || pos==b.frameCount) { Sleep(10); continue; }
    auto n=std::min<std::uint32_t>(1024,b.frameCount-pos);
    auto written=output_.write(b.bytes.data()+static_cast<std::size_t>(pos)*frameBytes,n,frameBytes);
    if (!written) Sleep(2);
    pos+=written;
  }
  if (SUCCEEDED(com)) CoUninitialize();
  log("playback finished");
  running_=false;
}
void WavPlayer::log(const std::string& message){if(logPath_.empty())return;std::ofstream f(logPath_,std::ios::app);if(f)f << message << std::endl;}
void WavPlayer::stop() {
  running_=false;
  if (thread_.joinable()) thread_.join();
  output_.stop();
  sampleRate_=0;
  totalFrames_=0;
  positionFrames_=0;
}
}





