#include "detail_view.h"
#include <cstring>

namespace lx::platform {
DetailLayout::DetailLayout(const Layout& layout) {
  const int left=Layout::rail,w=layout.right+20-left,h=layout.footer;
  int column=w*38/100;
  int size=std::min({column-44,h-177,416});
  art={left+(column-size)/2,std::max(24,(h-size-102)/2),size,size};
  for (int i=0;i<3;++i) fields[i]={art.x,art.bottom()+14+i*27,column-(art.x-left)-4,27};
  close={layout.right-95,14,95,32};
  lyrics={left+column+12,55,w-column-40,h-126};
  int gap=6,width=std::min(108,(lyrics.w-3*gap)/4);
  int x=lyrics.x+(lyrics.w-4*width-3*gap)/2;
  for (auto& button:actions) {button={x,h-54,width,32};x+=width+gap;}
}
void DetailView::resetSong() {
  frozen=-1;
  rows.clear();
  feedback.clear();
  feedbackUntil=0;
}
void DetailView::freeze(int active,size_t chars) {
  frozen=frozen<0 ? std::max(0,active) : -1;
  frozenChars=chars;
}
void DetailView::scroll(int steps,const Lyrics& lines) {
  if (frozen<0 || lines.empty()) return;
  frozen=std::clamp(frozen+steps,0,int(lines.size())-1);
  frozenChars=0;
}
int DetailView::lineAt(int x,int y) const {
  for (auto& [box,index]:rows) if (box.contains(x,y)) return index;
  return -1;
}
std::wstring lyricText(const Lyrics& lines,const Preferences& prefs,int only) {
  std::wstring text;
  int n=int(lines.size());
  for (int i=std::max(0,only);i<n;++i) {
    if (!text.empty()) text+=L"\r\n";
    text+=lines[i].second;
    auto sub=lines[i].extra(prefs[P::Translation],prefs[P::Roman],prefs[P::Swap]);
    if (!sub.empty()) text+=L"\r\n"+sub;
    if (only>=0) break;
  }
  return text;
}
void copyText(HWND owner,const std::wstring& text) {
  if (text.empty()) return;
  size_t size=(text.size()+1)*sizeof(wchar_t);
  HGLOBAL block=GlobalAlloc(GMEM_MOVEABLE,size);
  auto data=block ? GlobalLock(block) : nullptr;
  if (data) {
    std::memcpy(data,text.c_str(),size);
    GlobalUnlock(block);
    if (OpenClipboard(owner)) {
      bool ok=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,block);
      CloseClipboard();
      if (ok) return;
    }
  }
  if (block) GlobalFree(block);
  throw std::runtime_error("无法写入剪贴板，请稍后再试");
}
void DetailView::paint(HDC dc,const Layout& layout,int dpi,HFONT normal,HFONT small,HFONT bold,HFONT title,
                       HBITMAP cover,bool customBackground,const std::array<std::wstring,3>& fields,const Lyrics& lyrics,
                       const Preferences& prefs,int active,size_t sung,bool dragging,const wchar_t* empty) {
  const DetailLayout frame(layout);
  int x=Layout::rail,w=layout.right+20-x,h=layout.footer-5;
  auto px=[&](int v){return MulDiv(v,dpi,96);};
  auto bounds=[&](Box b){return RECT{px(b.x),px(b.y),px(b.right()),px(b.bottom())};};
  auto area=bounds({x,0,w,h});
  if (!RectVisible(dc,&area)) return;
  auto text=[&](Box b,const std::wstring& value,HFONT font,COLORREF color,UINT align=DT_LEFT) {
    auto rect=bounds(b);
    auto old=SelectObject(dc,font);
    SetTextColor(dc,color);
    DrawTextW(dc,value.c_str(),-1,&rect,DT_NOPREFIX|DT_END_ELLIPSIS|DT_SINGLELINE|DT_VCENTER|align);
    SelectObject(dc,old);
  };
  constexpr auto ink=RGB(42,64,56);
  const auto accent=customBackground ? RGB(0,94,65) : RGB(21,133,91);
  const auto muted=customBackground ? RGB(51,72,65) : RGB(92,113,105);
  const auto faded=customBackground ? RGB(74,97,89) : RGB(143,157,151);
  auto pill=[&](Box b,COLORREF color,int radius=9) {
    auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
    auto oldBrush=SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,color);
    RoundRect(dc,px(b.x),px(b.y),px(b.right()),px(b.bottom()),px(radius),px(radius));
    SelectObject(dc,oldPen);SelectObject(dc,oldBrush);
  };
  SetBkMode(dc,TRANSPARENT);
  auto art=frame.art;
  BITMAP bmp{};
  HDC src=cover && GetObjectW(cover,sizeof(bmp),&bmp) ? CreateCompatibleDC(dc) : nullptr;
  auto previous=src ? SelectObject(src,cover) : nullptr;
  if (previous) {
    // Draw directly from the same thumbnail as the player bar. Converting the
    // bitmap and applying a GDI+ color matrix on every lyric tick is expensive.
    const int side=std::min(bmp.bmWidth,bmp.bmHeight);
    if (!customBackground) {
      int sw=std::max(1,side*w/std::max(w,h)),sh=std::max(1,side*h/std::max(w,h));
      GdiAlphaBlend(dc,area.left,area.top,area.right-area.left,area.bottom-area.top,src,
                    (bmp.bmWidth-sw)/2,(bmp.bmHeight-sh)/2,sw,sh,{AC_SRC_OVER,0,22,0});
    }
    auto r=bounds(art);
    int state=SaveDC(dc);
    if (state) {
      auto clip=CreateRoundRectRgn(r.left,r.top,r.right+1,r.bottom+1,px(18),px(18));
      if (clip) {ExtSelectClipRgn(dc,clip,RGN_AND);DeleteObject(clip);}
      SetStretchBltMode(dc,HALFTONE);
      SetBrushOrgEx(dc,0,0,nullptr);
      StretchBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,src,
                 (bmp.bmWidth-side)/2,(bmp.bmHeight-side)/2,side,side,SRCCOPY);
      RestoreDC(dc,state);
    }
    SelectObject(src,previous);
  } else {
    pill(art,RGB(219,242,232),20);
    text(art,L"♫",title,accent,DT_CENTER);
  }
  if (src) DeleteDC(src);
  constexpr const wchar_t* keys[]{L"歌曲名",L"艺术家",L"专辑名"};
  for (int i=0;i<3;++i) {
    auto b=frame.fields[i];
    text({b.x,b.y,58,b.h},keys[i],small,muted);
    text({b.x+58,b.y,b.w-58,b.h},fields[i].empty()?L"—":fields[i],normal,ink);
  }
  text({art.x,art.bottom()+98,art.w,23},L"右键单击信息即可复制",small,muted);
  pill(frame.close,RGB(227,244,236));
  text(frame.close,L"收起歌词",normal,accent,DT_CENTER);
  auto region=frame.lyrics;
  auto hint=!feedback.empty()?feedback:frozen>=0 ? L"歌词已冻结，滚轮浏览，右键复制当前行" : L"右键单击歌词可复制该行";
  text({region.x,14,region.w-98,32},hint,small,muted);
  const wchar_t* buttons[]{L"复制歌词",frozen>=0?L"恢复同步":L"冻结歌词",left?L"恢复对齐":L"左对齐",L"加入歌单"};
  for (int i=0;i<4;++i) {
    bool selected=(i==1 && frozen>=0) || (i==2 && left) || i==3;
    auto b=frame.actions[i];
    pill(b,selected?accent:RGB(226,244,235));
    text(b,buttons[i],small,selected?RGB(255,255,255):lyrics.empty()?muted:accent,DT_CENTER);
  }
  rows.clear();
  if (lyrics.empty()) {text(region,empty,bold,muted,DT_CENTER);return;}
  if (frozen>=0) {active=frozen;sung=frozenChars;}
  int center=std::clamp(active,0,int(lyrics.size())-1);
  auto align=left || prefs[P::Align]==0 ? DT_LEFT : prefs[P::Align]==1 ? DT_CENTER : DT_RIGHT;
  auto clip=bounds(region);
  int saved=SaveDC(dc);
  IntersectClipRect(dc,clip.left,clip.top,clip.right,clip.bottom);
  // Measure only visible rows. Wrap long lines and their translations independently.
  auto row=[&](int i,int anchor,int direction) {
    auto& line=lyrics[i];
    auto sub=line.extra(prefs[P::Translation],prefs[P::Roman],prefs[P::Swap]);
    auto value=line.second;
    if (dragging && i==center) {
      wchar_t stamp[32]{};
      auto sec=unsigned(std::clamp(line.first,0.,864000.));
      swprintf(stamp,32,L"%02u:%02u   ",sec/60,sec%60);
      value=stamp+value;
    }
    auto font=i==center && prefs[P::Zoom]?title:bold;
    auto measure=[&](const std::wstring& s,HFONT f) {
      if (s.empty()) return 0;
      auto old=SelectObject(dc,f);
      RECT r{0,0,px(region.w),0};
      DrawTextW(dc,s.c_str(),-1,&r,DT_NOPREFIX|DT_CALCRECT|DT_WORDBREAK);
      SelectObject(dc,old);
      return std::min(region.h/2,MulDiv(r.bottom,96,dpi)+3);
    };
    int a=measure(value,font),b=measure(sub,normal);
    int height=std::max(30,a+b);
    int top=direction==0?anchor-height/2:direction<0?anchor-height:anchor;
    Box box{region.x,top,region.w,height};
    // Avoid leaving a thin, unreadable fragment of a neighbouring row.
    if (direction && (box.y<region.y || box.bottom()>region.bottom())) return box;
    rows.emplace_back(box,i);
    auto draw=[&](Box b,const std::wstring& s,HFONT f,COLORREF c) {
      auto old=SelectObject(dc,f);
      auto rect=bounds(b);
      SetTextColor(dc,c);
      DrawTextW(dc,s.c_str(),-1,&rect,DT_WORDBREAK|DT_NOPREFIX|DT_END_ELLIPSIS|align);
      SelectObject(dc,old);
    };
    bool karaoke=i==center && !dragging && !line.words.empty();
    auto tint=i==center?accent:abs(i-center)>1?faded:muted;
    Box main{region.x,top,region.w,a};
    draw(main,value,font,karaoke?ink:tint);
    if (karaoke && sung) {
      auto old=SelectObject(dc,font);
      SIZE full{},part{};
      GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&full);
      GetTextExtentPoint32W(dc,value.c_str(),int(std::min(sung,value.size())),&part);
      SelectObject(dc,old);
      auto r=bounds(main);
      int start=align==DT_LEFT?r.left:align==DT_CENTER?(r.left+r.right-full.cx)/2:r.right-full.cx;
      auto state=SaveDC(dc);
      IntersectClipRect(dc,r.left,r.top,std::max<int>(r.left,start)+part.cx,r.bottom);
      draw(main,value,font,accent);
      RestoreDC(dc,state);
    }
    if (b) draw({region.x,top+a,region.w,b},sub,normal,tint);
    return box;
  };
  auto current=row(center,region.y+region.h/2,0);
  int y=current.y-19;
  for (int i=center-1;i>=0 && y>region.y;--i) y=row(i,y,-1).y-19;
  y=current.bottom()+19;
  for (int i=center+1;i<int(lyrics.size()) && y<region.bottom();++i) y=row(i,y,1).bottom()+19;
  RestoreDC(dc,saved);
}
}
