#pragma once
#include "wav_decoder.h"
#include <memory>
#include <atomic>
struct IMFSourceReader;

namespace lx::audio {
class MediaDecoder {
 public:
  MediaDecoder();
  MediaDecoder(const MediaDecoder&)=delete;
  ~MediaDecoder();
  bool open(const std::filesystem::path&,AudioBlock&);
  bool seek(uint64_t frame);
  bool read(AudioBlock&,const std::atomic_bool* running=nullptr);
 private:
  struct Flac;
  std::unique_ptr<Flac> flac_;
  IMFSourceReader* reader_{};
  bool initialized_{},end_{};
  uint64_t target_{};
  unsigned rate_{};
};
}
