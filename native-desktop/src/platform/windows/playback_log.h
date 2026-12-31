#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>

namespace lx::platform {
// The UI feeds a cumulative, seek-independent playback clock for each track.
// The writer owns no player, window or library handles.
class PlaybackLog {
 public:
  ~PlaybackLog();
  void configure(std::filesystem::path directory,bool history,bool duration);
  void sample(const std::string& title,std::uint64_t playedMs);
  void restartClock() {previous_=0;} // Same song after an audio device change.
  void finish();
  void shutdown();
  bool takeError() {return failed_.exchange(false);}
 private:
  void writeDuration();
  void append(const wchar_t* file,std::string line);
  void run();
  std::filesystem::path directory_;
  bool history_{},duration_{},recorded_{};
  std::uint64_t previous_{},durationMs_{};
  std::string durationTitle_;
  struct Entry {std::filesystem::path path;std::string line;};
  std::deque<Entry> queue_;
  std::mutex mutex_;
  std::condition_variable ready_;
  std::thread writer_;
  bool closing_{};
  std::atomic_bool failed_{};
};
}
