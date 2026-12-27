#pragma once
#include <cstdint>
#include <vector>
namespace lx::audio { class WasapiOutput { public: WasapiOutput()=default; ~WasapiOutput(); bool initialize(); bool write(const std::uint8_t* bytes,std::uint32_t frames,std::uint32_t bytesPerFrame); void stop(); bool ready()const noexcept{return ready_;} private: bool ready_{false};
#ifdef _WIN32
 void* client_{nullptr}; void* render_{nullptr}; std::uint32_t bufferFrames_{0};
#endif
}; }
