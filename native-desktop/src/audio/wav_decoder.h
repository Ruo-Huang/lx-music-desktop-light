#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace lx::audio {
// Interleaved float frames. A decoder owns only the current block.
struct AudioBlock {
  std::vector<float> samples;
  unsigned rate{}, channels{};
  uint64_t frames{};
};
class WavDecoder {
 public:
  bool open(const std::filesystem::path&, AudioBlock&);
  bool seek(uint64_t frame);
  bool read(AudioBlock&);
 private:
  std::ifstream file_;
  uint64_t start_{}, remaining_{}, size_{};
  unsigned stride_{}, width_{};
  std::vector<unsigned char> bytes_;
};
}
