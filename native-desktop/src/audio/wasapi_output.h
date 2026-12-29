#pragma once
#include <cstdint>
namespace lx::audio { class WasapiOutput { public: WasapiOutput()=default; ~WasapiOutput(); bool initialize(std::uint32_t,std::uint16_t,std::uint16_t); void reset(); void setVolume(float volume); std::uint32_t write(const std::uint8_t*,std::uint32_t,std::uint32_t); void stop(); bool ready()const noexcept{return ready_;} std::uint32_t errorCode() const noexcept{return errorCode_;} std::uint32_t sampleRate()const noexcept{return sampleRate_;} std::uint16_t channels()const noexcept{return channels_;} std::uint16_t bitsPerSample()const noexcept{return bitsPerSample_;} private: bool ready_{false}; std::uint32_t errorCode_{0}; std::uint32_t sampleRate_{0}; std::uint16_t channels_{0}; std::uint16_t bitsPerSample_{0};
#ifdef _WIN32
 void* client_{nullptr};void* render_{nullptr};std::uint32_t bufferFrames_{0};
#endif
 public:
  std::uint32_t queuedFrames() const;
}; }


