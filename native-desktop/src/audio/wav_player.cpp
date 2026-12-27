#include "wav_player.h"
#ifdef _WIN32
#include <windows.h>
#endif
namespace lx::audio {
WavPlayer::~WavPlayer(){stop();}
bool WavPlayer::start(const std::filesystem::path& path,std::string* error){stop();PcmBuffer b;if(!WavDecoder::decode(path,b,error))return false;if(!output_.initialize()){if(error)*error="WASAPI initialization failed";return false;}running_=true;thread_=std::thread(&WavPlayer::run,this,std::move(b));return true;}
void WavPlayer::run(PcmBuffer b){const std::uint32_t frameBytes=b.channels*(b.bitsPerSample/8);std::uint32_t pos=0;while(running_&&pos<b.frameCount){std::uint32_t n=std::min<std::uint32_t>(1024,b.frameCount-pos);output_.write(b.bytes.data()+static_cast<std::size_t>(pos)*frameBytes,n,frameBytes);pos+=n;
#ifdef _WIN32
 Sleep(static_cast<DWORD>(1000.0*n/b.sampleRate));
#endif
}output_.stop();running_=false;}
void WavPlayer::stop(){running_=false;if(thread_.joinable())thread_.join();output_.stop();}
}
