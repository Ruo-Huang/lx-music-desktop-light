#pragma once
#include "preferences.h"
#include "wallpaper.h"
#include "window_layout.h"

namespace lx::platform {
constexpr UINT captureKey=WM_APP+25;
class SettingsView {
 public:
  HWND window{};
  Preferences* prefs{};
  HFONT font{},heading{},small{};
  int dpi=96,section=0,capture=-1;
  ULONGLONG deadline{};
  bool logError{},importing{};
  Wallpaper wallpaper;
  std::wstring wallpaperError;
  std::array<bool,int(Action::Count)> conflicts{};
  void create(HWND parent,Preferences& settings);
  void refresh();
  void select(int target);
 private:
  struct Hit { RECT bounds; int id,value; };
  std::vector<Hit> hits;
  int scroll{},limit{},hover=-1,focus=-1;
  void paint();
  void move(int pos);
  void activate(Hit);
  int at(LPARAM point);
  static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
};
}
