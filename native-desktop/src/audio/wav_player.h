#pragma once
#include <atomic>
#include <filesystem>
#include <thread>
#include <future>
#include <cstdint>

namespace lx::audio {
class WavPlayer {
 public:
  ~WavPlayer();
  bool start(const std::filesystem::path&,std::string* error=nullptr,
             const std::filesystem::path& logPath={},bool maxChannels=false,double startSeconds=0);
  void stop();
  void seekFraction(double);
  void setVolume(float volume){volume_=volume;}
  void setPaused(bool paused){paused_=paused;}
  bool paused() const {return paused_;}
  bool ended() const {return ended_;}
  bool failed() const {return failed_;}
  uint64_t positionFrames() const {return positionFrames_;}
  uint64_t playedMs() const {
    auto rate=sampleRate();
    return rate ? playedFrames_.load()*1000/rate : 0;
  }
  uint64_t totalFrames() const {return totalFrames_;}
  unsigned sampleRate() const {return sampleRate_;}
 private:
  void run(const std::filesystem::path&,bool,double,std::promise<std::string>&);
  void log(const std::string&);
  std::thread thread_;
  std::filesystem::path logPath_;
  std::atomic<bool> running_{},paused_{},ended_{},failed_{};
  std::atomic<float> volume_{1};
  std::atomic<uint64_t> positionFrames_{},totalFrames_{},playedFrames_{},seekFrame_{UINT64_MAX};
  std::atomic<unsigned> sampleRate_{};
};
}
