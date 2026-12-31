#pragma once
#include <windows.h>
#include "lyrics.h"
#include "online/service.h"
#include <memory>
#include <stop_token>
#include <vector>
#include "core/playlist.h"

namespace lx::platform {
using CoverImage=std::shared_ptr<std::remove_pointer_t<HBITMAP>>;
std::string encodeCover(const CoverImage&);
CoverImage loadCover(const core::Track& song,bool allowNetwork,std::stop_token stop);
LyricData lyricsFor(const core::Track& song,bool allowNetwork,bool refresh,std::stop_token stop,
                    online::SourceSession* session=nullptr);
bool publishLyrics(const std::filesystem::path&,const std::string&,bool replace,std::stop_token);
void clearLyricsCache();
}
