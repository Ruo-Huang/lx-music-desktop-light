#include "wasapi_output.h"
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <cstring>
#pragma comment(lib,"ole32.lib")
#endif
namespace lx::audio {
WasapiOutput::~WasapiOutput(){stop();}
bool WasapiOutput::initialize(std::uint32_t sampleRate,std::uint16_t channels,std::uint16_t bitsPerSample){
  errorCode_=0;
#ifdef _WIN32
 HRESULT initHr=CoInitializeEx(nullptr,COINIT_MULTITHREADED); if(FAILED(initHr)){errorCode_=static_cast<std::uint32_t>(initHr); return false;}
 IMMDeviceEnumerator* e=nullptr; HRESULT hr=CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e); if(FAILED(hr)){errorCode_=static_cast<std::uint32_t>(hr); return false;}
 IMMDevice* d=nullptr; hr=e->GetDefaultAudioEndpoint(eRender,eConsole,&d); e->Release(); if(FAILED(hr)) return false;
 IAudioClient* c=nullptr; hr=d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&c); d->Release(); if(FAILED(hr)) return false;
 WAVEFORMATEX f{}; f.wFormatTag=WAVE_FORMAT_PCM; f.nChannels=channels; f.nSamplesPerSec=sampleRate; f.wBitsPerSample=bitsPerSample; f.nBlockAlign=static_cast<WORD>(channels*(bitsPerSample/8)); f.nAvgBytesPerSec=f.nSamplesPerSec*f.nBlockAlign; hr=c->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,10000000,0,&f,nullptr); if(FAILED(hr)){errorCode_=static_cast<std::uint32_t>(hr); c->Release();return false;}
 IAudioRenderClient* r=nullptr; c->GetService(__uuidof(IAudioRenderClient),(void**)&r); c->GetBufferSize(&bufferFrames_); client_=c; render_=r; ready_=r!=nullptr; if(!ready_){errorCode_=static_cast<std::uint32_t>(E_FAIL);return false;} HRESULT startHr=c->Start(); if(FAILED(startHr)){errorCode_=static_cast<std::uint32_t>(startHr);ready_=false;} return ready_;
#else
 return false;
#endif
}
bool WasapiOutput::write(const std::uint8_t* bytes,std::uint32_t frames,std::uint32_t bytesPerFrame){
#ifdef _WIN32
 if(!ready_||!bytes)return false; auto* c=static_cast<IAudioClient*>(client_); auto* r=static_cast<IAudioRenderClient*>(render_); UINT32 padding=0; if(FAILED(c->GetCurrentPadding(&padding)))return false; UINT32 available=bufferFrames_-padding; UINT32 count=frames<available?frames:available; if(!count)return true; BYTE* dst=nullptr; if(FAILED(r->GetBuffer(count,&dst)))return false; std::memcpy(dst,bytes,count*bytesPerFrame); r->ReleaseBuffer(count,0); return true;
#else
 (void)bytes;(void)frames;(void)bytesPerFrame;return false;
#endif
}
void WasapiOutput::stop(){
#ifdef _WIN32
 if(client_)static_cast<IAudioClient*>(client_)->Stop(); if(render_)static_cast<IAudioRenderClient*>(render_)->Release(); if(client_)static_cast<IAudioClient*>(client_)->Release(); client_=nullptr;render_=nullptr;ready_=false;bufferFrames_=0;CoUninitialize();
#else
 ready_=false;
#endif
}
}



