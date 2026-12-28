#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
namespace lx::platform { class WindowsShell { public: bool initialize(HWND main); void shutdown(); void toggleLyrics(); private: HWND main_{nullptr}; HWND lyrics_{nullptr}; NOTIFYICONDATAW tray_{}; ITaskbarList3* taskbar_{nullptr}; static LRESULT CALLBACK lyricsProc(HWND,UINT,WPARAM,LPARAM); }; }
#endif
