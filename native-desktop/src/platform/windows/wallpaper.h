#pragma once
#include "now_playing.h"
#include "preferences.h"

namespace lx::platform {
struct Wallpaper {
  static constexpr auto key="ui.wallpaper";
  CoverImage image;
  RECT area{}; // Main client coordinates, shared by the parent and child controls.
  struct Import { CoverImage image; std::string encoded; };
  static Import prepare(const std::filesystem::path& path);
  void restore(const std::string& encoded);
  void paint(HDC dc,const Preferences& prefs,HWND child=nullptr) const;
};
}
