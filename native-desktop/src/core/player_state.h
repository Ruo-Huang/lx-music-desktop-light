#pragma once
#include <cstdint>
#include <string>
namespace lx::core {
enum class PlaybackState { Stopped, Loading, Ready, Playing, Paused, Buffering, Ended, Error };
struct PlayerEvent { PlaybackState state; std::string trackId; std::string message; };
class PlayerState {
 public:
  void setTrack(std::string id, std::string title);
  void play(); void pause(); void stop(); void setPosition(std::int64_t milliseconds);
  PlaybackState state() const noexcept { return state_; }
  const std::string& trackId() const noexcept { return trackId_; }
  const std::string& title() const noexcept { return title_; }
  std::int64_t position() const noexcept { return positionMs_; }
 private:
  PlaybackState state_{PlaybackState::Stopped}; std::string trackId_; std::string title_; std::int64_t positionMs_{0};
};
}
