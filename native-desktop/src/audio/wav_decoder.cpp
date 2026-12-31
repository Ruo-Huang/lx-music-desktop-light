#include "wav_decoder.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace lx::audio {
namespace {
unsigned le(const unsigned char* p, unsigned bytes) {
  unsigned n=0;
  for (unsigned i=0;i<bytes;++i) n|=unsigned(p[i])<<(8*i);
  return n;
}
}
bool WavDecoder::open(const std::filesystem::path& path, AudioBlock& out) {
  file_.open(path,std::ios::binary|std::ios::ate);
  if (!file_ || file_.tellg()<12) return false;
  auto length=uint64_t(file_.tellg());
  file_.seekg(0);
  unsigned char h[16];
  auto take=[&](int n){return bool(file_.read(reinterpret_cast<char*>(h),n));};
  if (!take(12) || std::memcmp(h,"RIFF",4) || std::memcmp(h+8,"WAVE",4)) return false;
  length=std::min(length,uint64_t(le(h+4,4))+8);
  for (uint64_t offset=12;offset+8<=length && (!stride_ || !size_);) {
    file_.seekg(offset);
    if (!take(8)) return false;
    auto n=le(h+4,4);
    offset+=8;
    if (offset+n>length) return false;
    if (!std::memcmp(h,"fmt ",4)) {
      if (n<16 || !take(16) || le(h,2)!=1) return false;
      out.channels=le(h+2,2);
      out.rate=le(h+4,4);
      stride_=le(h+12,2);
      auto bits=le(h+14,2);
      if (bits!=16 && bits!=24 && bits!=32) return false;
      width_=bits/8;
      if (!out.channels || out.channels>32 || !out.rate || stride_!=out.channels*width_) return false;
    } else if (!std::memcmp(h,"data",4)) {
      start_=offset;
      size_=n;
    }
    offset+=uint64_t(n)+(n&1u);
  }
  if (!stride_ || !size_ || size_%stride_) return false;
  out.frames=size_/stride_;
  return seek(0);
}
bool WavDecoder::seek(uint64_t frame) {
  if (!stride_ || frame>size_/stride_) return false;
  remaining_=size_-frame*stride_;
  file_.clear();
  return bool(file_.seekg(start_+frame*stride_));
}
bool WavDecoder::read(AudioBlock& out) {
  if (!remaining_) return false;
  auto count=std::min<uint64_t>(remaining_,4096*stride_);
  bytes_.resize(count);
  if (!file_.read(reinterpret_cast<char*>(bytes_.data()),count))
    throw std::runtime_error("WAV 数据提前结束");
  remaining_-=count;
  out.samples.resize(count/width_);
  for (size_t i=0;i<out.samples.size();++i) {
    auto bits=le(bytes_.data()+i*width_,width_)<<(32-width_*8);
    out.samples[i]=static_cast<int32_t>(bits)/2147483648.f;
  }
  return true;
}
}
