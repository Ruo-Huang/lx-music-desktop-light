#pragma once
#include "wasapi_output.h"
#include "wav_decoder.h"
#include <atomic>
#include <filesystem>
#include <thread>
namespace lx::audio { class WavPlayer { public: ~WavPlayer(); bool start(const std::filesystem::path& path,std::string* error=nullptr); void stop(); private: void run(PcmBuffer buffer); std::atomic<bool> running_{false}; std::thread thread_; WasapiOutput output_; }; }
