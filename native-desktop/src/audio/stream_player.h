#pragma once
#include <string>
#include <cstdint>

struct IMFPMediaPlayer;
namespace lx::audio {
class StreamPlayer {
 public:
  StreamPlayer()=default;
  StreamPlayer(const StreamPlayer&)=delete;
  StreamPlayer& operator=(const StreamPlayer&)=delete;
  ~StreamPlayer();
  bool start(const std::wstring& url,float volume);
  void stop();
  bool active() const {return player_!=nullptr;}
  bool opening() const;
  bool ended() const;
  bool failed() const;
  bool paused() const;
  void setPaused(bool pause);
  void setVolume(float volume);
  void seekFraction(double position);
  std::uint64_t playedMs();
  std::uint32_t positionMs() const;
  std::uint32_t durationMs() const;
 private:
  std::uint64_t played_{},lastTick_{};
  std::uint32_t lastPosition_{};
  struct Events;
  Events* events_=nullptr;
  IMFPMediaPlayer* player_=nullptr;
};
}
