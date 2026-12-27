#pragma once
#include "wasapi_output.h"
#include "wav_decoder.h"
#include <atomic>
#include <filesystem>
#include <thread>
namespace lx::audio { class WavPlayer { public: ~WavPlayer(); bool start(const std::filesystem::path& path,std::string* error=nullptr,const std::filesystem::path& logPath={}); void stop(); private: void run(PcmBuffer buffer); void log(const std::string& message); std::atomic<bool> running_{false}; std::thread thread_; WasapiOutput output_; std::filesystem::path logPath_; }; }
