#include "media_decoder.h"
#ifdef _WIN32
#include <windows.h>
#include <cstring>
#define DR_FLAC_IMPLEMENTATION
#include <dr_flac.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <stdexcept>

namespace lx::audio {
using Microsoft::WRL::ComPtr;
constexpr DWORD audio=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
struct MediaDecoder::Flac {
  drflac* handle;
  uint64_t position{};
  explicit Flac(const std::filesystem::path& path):handle(drflac_open_file_w(path.c_str(),nullptr)) {}
  ~Flac() { if (handle) drflac_close(handle); }
};
MediaDecoder::MediaDecoder()=default;
MediaDecoder::~MediaDecoder() {
  if (reader_) reader_->Release();
  if (initialized_) MFShutdown();
}
bool MediaDecoder::open(const std::filesystem::path& path,AudioBlock& out) {
  // MF may estimate FLAC timestamps incorrectly after a seek. Use the stream's PCM index.
  if (_wcsicmp(path.extension().c_str(),L".flac")==0) {
    flac_=std::make_unique<Flac>(path);
    if (auto f=flac_->handle) {
      out.rate=f->sampleRate;
      out.channels=f->channels;
      out.frames=f->totalPCMFrameCount;
      return out.rate && out.channels;
    }
    flac_.reset();
  }
  initialized_=SUCCEEDED(MFStartup(MF_VERSION));
  if (!initialized_ || FAILED(MFCreateSourceReaderFromURL(path.c_str(),nullptr,&reader_))) return false;
  ComPtr<IMFMediaType> type,actual;
  if (FAILED(reader_->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS,FALSE)) ||
      FAILED(reader_->SetStreamSelection(audio,TRUE)) ||
      FAILED(MFCreateMediaType(&type)) ||
      FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
      FAILED(type->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_Float)) ||
      FAILED(reader_->SetCurrentMediaType(audio,nullptr,type.Get())) ||
      FAILED(reader_->GetCurrentMediaType(audio,&actual)) ||
      FAILED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate_)) ||
      FAILED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&out.channels)) ||
      !rate_ || !out.channels || out.channels>32) return false;
  out.rate=rate_;
  PROPVARIANT duration{};
  out.frames=0;
  if (SUCCEEDED(reader_->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,MF_PD_DURATION,&duration))
      && duration.vt==VT_UI8)
    out.frames=duration.uhVal.QuadPart*uint64_t(rate_)/10000000;
  PropVariantClear(&duration);
  return true;
}
bool MediaDecoder::seek(uint64_t frame) {
  if (flac_) {
    if (!drflac_seek_to_pcm_frame(flac_->handle,frame)) return false;
    flac_->position=frame;
    return true;
  }
  PROPVARIANT time{};
  time.vt=VT_I8;
  time.hVal.QuadPart=frame*10000000/rate_;
  if (FAILED(reader_->SetCurrentPosition(GUID_NULL,time))) return false;
  end_=false;
  target_=frame;
  return true;
}
bool MediaDecoder::read(AudioBlock& out,const std::atomic_bool* running) {
  if (flac_) {
    out.samples.resize(4096*out.channels);
    auto count=drflac_read_pcm_frames_f32(flac_->handle,4096,out.samples.data());
    flac_->position+=count;
    if (!count && flac_->position<flac_->handle->totalPCMFrameCount)
      throw std::runtime_error("FLAC 数据不完整或损坏");
    out.samples.resize(count*out.channels);
    return count!=0;
  }
  unsigned empty=0;
  while (!end_ && (!running || running->load())) {
    if (++empty>64) throw std::runtime_error("解码器连续返回空数据");
    DWORD flags{};
    LONGLONG stamp{};
    ComPtr<IMFSample> sample;
    if (FAILED(reader_->ReadSample(audio,0,nullptr,&flags,&stamp,&sample)) ||
        (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)))
      throw std::runtime_error("无法解码音频块");
    end_=flags&MF_SOURCE_READERF_ENDOFSTREAM;
    if (!sample) continue;
    ComPtr<IMFMediaBuffer> data;
    DWORD bytes{};
    if (FAILED(sample->ConvertToContiguousBuffer(&data)) || FAILED(data->GetCurrentLength(&bytes)) ||
        bytes>4*1024*1024 || bytes%(4*out.channels)) throw std::runtime_error("解码数据格式异常");
    if (bytes) empty=0;
    uint64_t start=std::max<LONGLONG>(0,stamp)*uint64_t(rate_)/10000000;
    auto skip=(target_>start ? target_-start : 0)*out.channels;
    if (skip>=bytes/4) continue;
    target_=0;
    out.samples.resize(bytes/4-skip);
    BYTE* src=nullptr;
    if (FAILED(data->Lock(&src,nullptr,nullptr))) throw std::runtime_error("无法读取音频块");
    std::memcpy(out.samples.data(),src+4*skip,out.samples.size()*4);
    data->Unlock();
    return true;
  }
  return false;
}
}
#endif
