#pragma once
#include "wav_decoder.h"
#include <filesystem>
namespace lx::audio { class MediaDecoder { public: static bool decode(const std::filesystem::path& path,PcmBuffer& output,std::string* error=nullptr); }; }
