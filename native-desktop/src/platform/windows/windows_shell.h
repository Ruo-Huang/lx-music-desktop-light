#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include "preferences.h"

namespace lx::platform {
class WindowsShell {
 public:
  bool initialize(HWND main);
  void shutdown();
  bool canHide() const {return trayAdded_;}
  bool lyricsVisible() const {return prefs_[P::Desktop];}
  void apply(const Preferences&);
  void update(bool paused);
  void setLyrics(const std::wstring&,const std::wstring& extra={},size_t sung=0,bool words=false);
  void setTaskbarProgress(uint64_t completed,uint64_t total,bool paused,double line=-1);
 private:
  HWND main_{},lyrics_{};
  bool trayAdded_{},positioned_{},words_{};
  NOTIFYICONDATAW tray_{};
  ITaskbarList3* taskbar_{};
  Preferences prefs_;
  std::wstring text_{L"暂无歌词"},extra_;
  size_t sung_{};
  int alpha_{};
  ULONGLONG lastTop_{};
  void constrain(RECT& rect);
  void paint();
  static LRESULT CALLBACK lyricsProc(HWND,UINT,WPARAM,LPARAM);
};
}
#endif
