#pragma once
#include <cstdint>
#include <vector>
namespace lx::audio {
class WasapiOutput {
 public:
  WasapiOutput() = default; ~WasapiOutput();
  bool initialize(); bool write(const float* interleaved, std::uint32_t frames); void stop();
  bool ready() const noexcept { return ready_; }
 private: bool ready_{false};
#ifdef _WIN32
  void* device_{nullptr}; void* client_{nullptr}; void* render_{nullptr};
#endif
};
}
