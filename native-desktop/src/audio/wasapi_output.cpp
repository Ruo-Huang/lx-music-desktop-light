#include "wasapi_output.h"
#ifdef _WIN32
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#pragma comment(lib,"ole32.lib")
#endif
namespace lx::audio {
WasapiOutput::~WasapiOutput(){stop();}
bool WasapiOutput::initialize(){
#ifdef _WIN32
 if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return false; IMMDeviceEnumerator* e=nullptr; if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,__uuidof(IMMDeviceEnumerator),(void**)&e))) return false; IMMDevice* d=nullptr; HRESULT hr=e->GetDefaultAudioEndpoint(eRender,eConsole,&d); e->Release(); if(FAILED(hr)) return false; IAudioClient* c=nullptr; hr=d->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,(void**)&c); d->Release(); if(FAILED(hr)) return false; WAVEFORMATEX* f=nullptr; c->GetMixFormat(&f); hr=c->Initialize(AUDCLNT_SHAREMODE_SHARED,0,10000000,0,f,nullptr); CoTaskMemFree(f); if(FAILED(hr)){c->Release();return false;} IAudioRenderClient* r=nullptr; c->GetService(__uuidof(IAudioRenderClient),(void**)&r); client_=c; render_=r; ready_=r!=nullptr; if(ready_) c->Start(); return ready_;
#else
 return false;
#endif
}
bool WasapiOutput::write(const float*,std::uint32_t){return ready_;}
void WasapiOutput::stop(){
#ifdef _WIN32
 if(client_) static_cast<IAudioClient*>(client_)->Stop(); if(render_)static_cast<IAudioRenderClient*>(render_)->Release(); if(client_)static_cast<IAudioClient*>(client_)->Release(); client_=nullptr;render_=nullptr;ready_=false;CoUninitialize();
#else
 ready_=false;
#endif
}
}
