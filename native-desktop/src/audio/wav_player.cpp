#include "wav_player.h"
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace lx::audio {
WavPlayer::~WavPlayer(){stop();}
bool WavPlayer::start(const std::filesystem::path& path,std::string* error,const std::filesystem::path& logPath){
  stop(); logPath_=logPath; PcmBuffer b;
  if(!WavDecoder::decode(path,b,error)){log("decode failed");return false;}
  log("decoded WAV frames="+std::to_string(b.frameCount));
  if(!output_.initialize(b.sampleRate,b.channels,b.bitsPerSample)){if(error)*error="WASAPI initialization failed";log("WASAPI initialization failed hr=0x"+std::to_string(output_.errorCode()));return false;}
  log("WASAPI started"); running_=true; thread_=std::thread(&WavPlayer::run,this,std::move(b)); return true;
}
void WavPlayer::run(PcmBuffer b){const std::uint32_t frameBytes=b.channels*(b.bitsPerSample/8);std::uint32_t pos=0;while(running_&&pos<b.frameCount){std::uint32_t n=std::min<std::uint32_t>(1024,b.frameCount-pos);std::uint32_t written=output_.write(b.bytes.data()+static_cast<std::size_t>(pos)*frameBytes,n,frameBytes);if(!written){Sleep(2);continue;}pos+=written;
#ifdef _WIN32
Sleep(static_cast<DWORD>(1000.0*n/b.sampleRate));
#endif
}output_.stop();log("playback finished");running_=false;}
void WavPlayer::log(const std::string& message){if(logPath_.empty())return;std::ofstream f(logPath_,std::ios::app);if(f)f<<message<<'\n';}
void WavPlayer::stop(){running_=false;if(thread_.joinable())thread_.join();output_.stop();}
}


