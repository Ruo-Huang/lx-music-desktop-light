#include "media_decoder.h"
#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <wmcodecdsp.h>
#endif
namespace lx::audio {
bool MediaDecoder::decode(const std::filesystem::path& path,PcmBuffer& out,std::string* error){
#ifdef _WIN32
 HRESULT hr=MFStartup(MF_VERSION);if(FAILED(hr)){if(error)*error="MFStartup failed";return false;} IMFSourceReader* reader=nullptr;hr=MFCreateSourceReaderFromURL(path.wstring().c_str(),nullptr,&reader);if(FAILED(hr)){if(error)*error="Media Foundation cannot open file";MFShutdown();return false;} IMFMediaType* type=nullptr;MFCreateMediaType(&type);type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio);type->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_Float);hr=reader->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,nullptr,type);type->Release();if(FAILED(hr)){reader->Release();MFShutdown();if(error)*error="Media Foundation audio format unavailable";return false;} IMFMediaType* current=nullptr;reader->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,&current);UINT32 rate=0,channels=0;current->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate);current->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels);current->Release();out.sampleRate=rate;out.channels=static_cast<std::uint16_t>(channels);out.bitsPerSample=32;out.bytes.clear();while(true){DWORD flags=0;IMFSample* sample=nullptr;LONGLONG time=0;hr=reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM,0,nullptr,&flags,&time,&sample);if(FAILED(hr))break;if(flags&MF_SOURCE_READERF_ENDOFSTREAM){if(sample)sample->Release();break;}if(sample){IMFMediaBuffer* buffer=nullptr;if(SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))){BYTE* data=nullptr;DWORD len=0;buffer->Lock(&data,nullptr,&len);out.bytes.insert(out.bytes.end(),data,data+len);buffer->Unlock();buffer->Release();}sample->Release();}}out.frameCount=static_cast<std::uint32_t>(out.bytes.size()/(out.channels*4));reader->Release();MFShutdown();if(out.frameCount==0){if(error)*error="Media Foundation produced no audio frames";return false;}return true;
#else
 (void)path;(void)out;if(error)*error="Media Foundation is only available on Windows";return false;
#endif
}
}

