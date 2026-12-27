#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>
namespace lx::audio {
struct PcmBuffer { std::vector<std::uint8_t> bytes; std::uint32_t sampleRate{0}; std::uint16_t channels{0}; std::uint16_t bitsPerSample{0}; std::uint32_t frameCount{0}; };
class WavDecoder { public: static bool decode(const std::filesystem::path& path, PcmBuffer& output, std::string* error=nullptr); };
}
