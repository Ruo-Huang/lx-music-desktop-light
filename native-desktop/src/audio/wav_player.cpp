#include "wav_player.h"
#ifdef _WIN32
#include "media_decoder.h"
#include "wasapi_output.h"
#include <windows.h>
#include <objbase.h>
#include <fstream>
#include <algorithm>

namespace lx::audio {
WavPlayer::~WavPlayer(){stop();}
bool WavPlayer::start(const std::filesystem::path& path,std::string* error,
                      const std::filesystem::path& logPath,bool maxChannels,double startSeconds) {
  stop();
  logPath_=logPath;
  running_=true;
  std::promise<std::string> opened;
  auto ready=opened.get_future();
  thread_=std::thread([this,path,maxChannels,startSeconds,opened=std::move(opened)]() mutable {
    auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    try {
      if (FAILED(com)) throw std::runtime_error("COM 初始化失败");
      run(path,maxChannels,startSeconds,opened);
    } catch (const std::exception& e) {
      failed_=true;
      log(e.what());
      if (sampleRate_==0) opened.set_value(e.what());
    }
    if (SUCCEEDED(com)) CoUninitialize();
    running_=false;
    log("playback finished");
  });
  auto message=ready.get();
  if (error) *error=message;
  return message.empty();
}
void WavPlayer::seekFraction(double fraction) {
  if (totalFrames_) seekFrame_=static_cast<uint64_t>(std::clamp(fraction,0.,1.)*totalFrames_);
}
void WavPlayer::run(const std::filesystem::path& path,bool maxChannels,double seconds,
                    std::promise<std::string>& opened) {
  WavDecoder wav;
  MediaDecoder media;
  AudioBlock block;
  bool pcm=_wcsicmp(path.extension().c_str(),L".wav")==0 && wav.open(path,block);
  if (!pcm && !media.open(path,block)) throw std::runtime_error("无法解码此音频文件");
  WasapiOutput output;
  output.initialize(block.rate,maxChannels);
  log("WASAPI started format="+std::to_string(output.mixRate())+"/"+std::to_string(output.channels())+
      "/32 input="+std::to_string(block.rate));
  log("streaming frames="+std::to_string(block.frames));
  totalFrames_=block.frames;
  if (seconds>0 && seconds*block.rate<block.frames) seekFrame_=uint64_t(seconds*block.rate);
  sampleRate_=block.rate;
  opened.set_value({});
  bool paused=false,eof=false;
  uint64_t written=0,previous=0,played=0;
  unsigned offset=0;
  while (running_) {
    if (auto requested=paused_.load(); paused!=requested) {
      paused=requested;
      output.pause(paused);
    }
    auto target=seekFrame_.exchange(UINT64_MAX);
    if (target!=UINT64_MAX) {
      output.reset(paused);
      eof=target==block.frames;
      if (!eof && !(pcm ? wav.seek(target) : media.seek(target)))
        throw std::runtime_error("跳转失败");
      written=previous=target;
      block.samples.clear();
      offset=0;
    }
    auto queued=output.queuedFrames();
    // Count consumed source frames only. Resetting the baseline at a seek
    // excludes discarded buffers and the jump itself, including resume offsets.
    auto position=written-std::min<uint64_t>(queued,written);
    if (position>previous) played+=position-previous;
    previous=position;
    playedFrames_=played;
    positionFrames_=position;
    if (paused || (eof && queued)) { Sleep(8); continue; }
    if (eof) {
      if (!written) throw std::runtime_error("没有可播放的音频帧");
      totalFrames_=written;
      ended_=true;
      break;
    }
    if (offset==block.samples.size()) {
      if (!(pcm ? wav.read(block) : media.read(block,&running_))) {eof=true;continue;}
      offset=0;
    }
    auto n=output.write(block.samples.data()+offset,(block.samples.size()-offset)/block.channels,
                        block.channels,volume_);
    written+=n;
    offset+=n*block.channels;
    if (!n) Sleep(4);
  }
}
void WavPlayer::log(const std::string& message) {
  if (!logPath_.empty()) std::ofstream(logPath_,std::ios::app)<<message<<std::endl;
}
void WavPlayer::stop() {
  running_=false;
  if (thread_.joinable()) thread_.join();
  sampleRate_=0;
  totalFrames_=0;
  positionFrames_=0;
  playedFrames_=0;
  seekFrame_=UINT64_MAX;
  paused_=false;
  ended_=false;
  failed_=false;
}
}
#endif
