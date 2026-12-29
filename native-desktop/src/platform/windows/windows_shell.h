#pragma once
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <string>
namespace lx::platform { class WindowsShell { public: bool initialize(HWND main); void shutdown(); void toggleLyrics(); bool lyricsVisible() const { return lyrics_ && IsWindowVisible(lyrics_); } void setLyrics(const std::wstring& text); void setTaskbarProgress(unsigned long long completed,unsigned long long total,bool paused); private: HWND main_{nullptr}; HWND lyrics_{nullptr}; NOTIFYICONDATAW tray_{}; ITaskbarList3* taskbar_{nullptr}; std::wstring lyricsText_{L"暂无歌词"}; static LRESULT CALLBACK lyricsProc(HWND,UINT,WPARAM,LPARAM); }; }
#endif
