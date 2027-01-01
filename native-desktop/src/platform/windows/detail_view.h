#pragma once
#include "lyrics.h"
#include "preferences.h"
#include "window_layout.h"

namespace lx::platform {
struct DetailLayout {
  Box art,lyrics,close;
  std::array<Box,3> fields;
  std::array<Box,4> actions;
  explicit DetailLayout(const Layout&);
};
struct DetailView {
  int frozen=-1;
  size_t frozenChars{};
  bool left{};
  std::wstring feedback;
  ULONGLONG feedbackUntil{};
  std::vector<std::pair<Box,int>> rows;
  void resetSong();
  void freeze(int active,size_t chars);
  void scroll(int steps,const Lyrics&);
  int lineAt(int x,int y) const;
  void paint(HDC,const Layout&,int dpi,HFONT normal,HFONT small,HFONT bold,HFONT title,
             HBITMAP cover,bool customBackground,const std::array<std::wstring,3>& fields,const Lyrics& lyrics,
             const Preferences&,int active,size_t sung,bool dragging,const wchar_t* empty);
};
std::wstring lyricText(const Lyrics&,const Preferences&,int only=-1);
void copyText(HWND,const std::wstring&);
}
