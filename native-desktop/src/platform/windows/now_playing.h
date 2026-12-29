#pragma once
#include <windows.h>
#include <memory>
#include <stop_token>
#include <vector>
#include "core/playlist.h"

namespace lx::platform {
using CoverImage=std::shared_ptr<std::remove_pointer_t<HBITMAP>>;
using Lyrics=std::vector<std::pair<double,std::wstring>>;
CoverImage loadCover(const core::Track& song,bool allowNetwork,std::stop_token stop);
Lyrics lyricsFor(const core::Track& song,bool allowNetwork,bool refresh,std::stop_token stop);
void clearLyricsCache();
}
