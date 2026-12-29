#include "wasapi_output.h"
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <cstring>

#endif
namespace lx::audio {
WasapiOutput::~WasapiOutput(){stop();}
bool WasapiOutput::initialize(std::uint32_t sampleRate,std::uint16_t channels,std::uint16_t bitsPerSample){
  errorCode_=0; (void)sampleRate; (void)channels; (void)bitsPerSample;
#ifndef _WIN32
  (void)sampleRate; (void)channels; (void)bitsPerSample;
#endif
#ifdef _WIN32
 // The owning UI thread initializes COM once for the lifetime of the player and file dialogs.
 IMMDeviceEnumerator* e=nullptr; HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); if(FAILED(hr)){errorCode_=static_cast<std::uint32_t>(hr); return false;}
 IMMDevice* d=nullptr; hr=e->GetDefaultAudioEndpoint(eRender,eConsole,&d); e->Release(); if(FAILED(hr)) return false;
 IAudioClient* c=nullptr; hr=d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&c); d->Release(); if(FAILED(hr)) return false;
 WAVEFORMATEX* mix=nullptr; hr=c->GetMixFormat(&mix); if(FAILED(hr)||!mix){errorCode_=static_cast<std::uint32_t>(hr); c->Release();return false;} sampleRate_=mix->nSamplesPerSec; channels_=mix->nChannels; bitsPerSample_=mix->wBitsPerSample; hr=c->Initialize(AUDCLNT_SHAREMODE_SHARED,0,10000000,0,mix,nullptr); CoTaskMemFree(mix); if(FAILED(hr)){errorCode_=static_cast<std::uint32_t>(hr); c->Release();return false;}
 IAudioRenderClient* r=nullptr; c->GetService(__uuidof(IAudioRenderClient),(void**)&r); c->GetBufferSize(&bufferFrames_); client_=c; render_=r; ready_=r!=nullptr; if(!ready_){errorCode_=static_cast<std::uint32_t>(E_FAIL);return false;} HRESULT startHr=c->Start(); if(FAILED(startHr)){errorCode_=static_cast<std::uint32_t>(startHr);ready_=false;} return ready_;
#else
 return false;
#endif
}
void WasapiOutput::reset(){
#ifdef _WIN32
 if(client_){auto* c=static_cast<IAudioClient*>(client_);c->Stop();c->Reset();c->Start();}
#endif
}
void WasapiOutput::setVolume(float volume){
#ifdef _WIN32
 if(client_){ISimpleAudioVolume* v=nullptr;if(SUCCEEDED(static_cast<IAudioClient*>(client_)->GetService(__uuidof(ISimpleAudioVolume),(void**)&v))){v->SetMasterVolume(volume,nullptr);v->Release();}}
#else
 (void)volume;
#endif
}std::uint32_t WasapiOutput::write(const std::uint8_t* bytes,std::uint32_t frames,std::uint32_t bytesPerFrame){
#ifdef _WIN32
 if(!ready_||!bytes)return 0; auto* c=static_cast<IAudioClient*>(client_); auto* r=static_cast<IAudioRenderClient*>(render_); UINT32 padding=0; if(FAILED(c->GetCurrentPadding(&padding)))return 0; UINT32 available=bufferFrames_-padding; UINT32 count=frames<available?frames:available; if(!count)return 0; BYTE* dst=nullptr; if(FAILED(r->GetBuffer(count,&dst)))return 0; std::memcpy(dst,bytes,count*bytesPerFrame); r->ReleaseBuffer(count,0); return count;
#else
 (void)bytes;(void)frames;(void)bytesPerFrame;return 0;
#endif
}
std::uint32_t WasapiOutput::queuedFrames() const {
#ifdef _WIN32
  UINT32 frames=0;
  if (client_ && SUCCEEDED(static_cast<IAudioClient*>(client_)->GetCurrentPadding(&frames))) return frames;
#endif
  return 0;
}
void WasapiOutput::stop(){
#ifdef _WIN32
 if(client_)static_cast<IAudioClient*>(client_)->Stop(); if(render_)static_cast<IAudioRenderClient*>(render_)->Release(); if(client_)static_cast<IAudioClient*>(client_)->Release(); client_=nullptr;render_=nullptr;ready_=false;bufferFrames_=0;sampleRate_=0;channels_=0;bitsPerSample_=0;
#else
 ready_=false;
#endif
}
}










