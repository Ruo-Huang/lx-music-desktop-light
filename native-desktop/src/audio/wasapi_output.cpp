#include "wasapi_output.h"
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <wrl/client.h>
#include <stdexcept>
#include <algorithm>

namespace lx::audio {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr) {
  if (FAILED(hr)) throw std::runtime_error("WASAPI 设备不可用 ("+std::to_string(hr)+")");
}
ComPtr<IMMDevice> device() {
  ComPtr<IMMDeviceEnumerator> devices;
  check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&devices)));
  ComPtr<IMMDevice> endpoint;
  check(devices->GetDefaultAudioEndpoint(eRender,eConsole,&endpoint));
  return endpoint;
}
}
std::wstring defaultDeviceId() {
  LPWSTR name{};
  try {check(device()->GetId(&name));} catch (...) {return {};}
  std::wstring value=name;
  CoTaskMemFree(name);
  return value;
}
WasapiOutput::~WasapiOutput() {
  auto client=static_cast<IAudioClient*>(client_);
  if (client) client->Stop();
  if (render_) static_cast<IAudioRenderClient*>(render_)->Release();
  if (client) client->Release();
}
void WasapiOutput::initialize(unsigned rate,bool maxChannels) {
  IAudioClient* client{};
  check(device()->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client)));
  client_=client;
  WAVEFORMATEX* mix{};
  check(client->GetMixFormat(&mix));
  mixRate_=mix->nSamplesPerSec;
  channels_=maxChannels ? mix->nChannels : std::min<unsigned>(mix->nChannels,2);
  WAVEFORMATEXTENSIBLE format{};
  if (channels_>2 && mix->wFormatTag==WAVE_FORMAT_EXTENSIBLE)
    format=*reinterpret_cast<WAVEFORMATEXTENSIBLE*>(mix);
  CoTaskMemFree(mix);
  if (!channels_ || channels_>32) throw std::runtime_error("设备声道数异常");
  auto& f=format.Format;
  if (channels_<=2) f.wFormatTag=WAVE_FORMAT_IEEE_FLOAT;
  else {
    f.wFormatTag=WAVE_FORMAT_EXTENSIBLE;
    f.cbSize=22;
    format.Samples.wValidBitsPerSample=32;
    format.SubFormat={3,0,0x10,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
  }
  f.nChannels=channels_;
  f.nSamplesPerSec=rate;
  f.wBitsPerSample=32;
  f.nBlockAlign=4*channels_;
  f.nAvgBytesPerSec=rate*f.nBlockAlign;
  // WASAPI resamples the bounded shared buffer. Padding and clock remain in source frames.
  check(client->Initialize(AUDCLNT_SHAREMODE_SHARED,
      AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
      1200000,0,&f,nullptr));
  check(client->GetService(__uuidof(IAudioRenderClient),&render_));
  check(client->GetBufferSize(&capacity_));
  check(client->Start());
}
void WasapiOutput::pause(bool paused) {
  auto client=static_cast<IAudioClient*>(client_);
  check(paused ? client->Stop() : client->Start());
}
void WasapiOutput::reset(bool paused) {
  if (!paused) pause(true);
  check(static_cast<IAudioClient*>(client_)->Reset());
  if (!paused) pause(false);
}
unsigned WasapiOutput::queuedFrames() const {
  UINT32 queued{};
  check(static_cast<IAudioClient*>(client_)->GetCurrentPadding(&queued));
  return queued;
}
unsigned WasapiOutput::write(const float* input,unsigned frames,unsigned channels,float gain) {
  auto count=std::min(frames,capacity_-queuedFrames());
  if (!count) return 0;
  BYTE* dst{};
  auto render=static_cast<IAudioRenderClient*>(render_);
  check(render->GetBuffer(count,&dst));
  auto out=reinterpret_cast<float*>(dst);
  for (unsigned i=0;i<count;++i,input+=channels) {
    if (channels_==1 && channels>=2) *out++=(input[0]+input[1])*0.5f*gain;
    else for (unsigned c=0;c<channels_;++c) {
      float sample=c<channels ? input[c] : (channels==1 && c==1 ? input[0] : 0.f);
      *out++=sample*gain;
    }
  }
  check(render->ReleaseBuffer(count,0));
  return count;
}
}
#endif
