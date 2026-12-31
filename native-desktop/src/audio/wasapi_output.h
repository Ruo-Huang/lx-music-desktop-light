#pragma once
#include <string>
#include <cstdint>

namespace lx::audio {
std::wstring defaultDeviceId();
class WasapiOutput {
 public:
  WasapiOutput()=default;
  WasapiOutput(const WasapiOutput&)=delete;
  ~WasapiOutput();
  void initialize(unsigned rate,bool maxChannels);
  void reset(bool paused);
  void pause(bool paused);
  unsigned write(const float* input,unsigned frames,unsigned channels,float volume);
  unsigned queuedFrames() const;
  unsigned channels() const {return channels_;}
  unsigned mixRate() const {return mixRate_;}
 private:
  void* client_{};
  void* render_{};
  unsigned channels_{},capacity_{},mixRate_{};
};
}
