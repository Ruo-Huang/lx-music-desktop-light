#pragma once
#include "wasapi_output.h"
#include "wav_decoder.h"
#include <atomic>
#include <filesystem>
#include <thread>
namespace lx::audio { class WavPlayer { public: ~WavPlayer(); bool start(const std::filesystem::path& path,std::string* error=nullptr,const std::filesystem::path& logPath={}); void stop(); void seekFraction(double fraction); void setVolume(float volume); void setPaused(bool paused){paused_=paused;} bool paused() const noexcept{return paused_;} std::uint32_t positionFrames() const noexcept{return positionFrames_;} std::uint32_t totalFrames() const noexcept{return totalFrames_;} std::uint32_t sampleRate() const noexcept{return sampleRate_;} private: void run(PcmBuffer buffer); void log(const std::string& message); std::atomic<bool> running_{false}; std::thread thread_; WasapiOutput output_; std::filesystem::path logPath_; std::atomic<bool> paused_{false}; std::atomic<std::uint32_t> positionFrames_{0}; std::atomic<std::uint32_t> totalFrames_{0}; std::atomic<std::uint32_t> sampleRate_{0}; std::atomic<std::uint32_t> seekFrame_{UINT32_MAX}; }; }




