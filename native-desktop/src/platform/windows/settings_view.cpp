#include "settings_view.h"
#include <windowsx.h>
#include <algorithm>

namespace lx::platform {
namespace {
constexpr auto white=RGB(255,255,255), green=RGB(30,155,106), ink=RGB(42,62,56),
  light=RGB(234,247,240), hoverColor=RGB(242,249,246);
std::wstring keyText(int key) {
  if (!key) return L"未设置";
  std::wstring text;
  if ((key>>8)&MOD_CONTROL) text+=L"Ctrl + ";
  if ((key>>8)&MOD_ALT) text+=L"Alt + ";
  if ((key>>8)&MOD_SHIFT) text+=L"Shift + ";
  if ((key>>8)&MOD_WIN) text+=L"Win + ";
  wchar_t name[64]{};
  int vk=key&255;
  if (vk>=VK_LEFT && vk<=VK_DOWN) return text+L"←↑→↓"[vk-VK_LEFT];
  auto code=MapVirtualKeyW(vk,MAPVK_VK_TO_VSC_EX);
  if (GetKeyNameTextW(LONG((code&255)<<16)|(code>255 ? 1<<24 : 0),name,64)) return text+name;
  return text+L"VK "+std::to_wstring(vk);
}
}
void SettingsView::create(HWND parent,Preferences& settings) {
  prefs=&settings;
  WNDCLASSW wc{};
  wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpszClassName=L"LXSettingsView";
  wc.lpfnWndProc=proc;
  wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  RegisterClassW(&wc);
  window=CreateWindowExW(0,wc.lpszClassName,L"设置",WS_CHILD|WS_VSCROLL|WS_TABSTOP|WS_CLIPSIBLINGS,
      0,0,0,0,parent,nullptr,wc.hInstance,this);
  if (!window) throw std::runtime_error("无法创建设置页");
}
void SettingsView::refresh() {
  if (window) InvalidateRect(window,nullptr,FALSE);
}
void SettingsView::select(int target) {
  section=target;
  hover=focus=-1;
  scroll=0;
  refresh();
}
void SettingsView::move(int pos) {
  scroll=std::clamp(pos,0,limit);
  hover=-1;
  refresh();
}
int SettingsView::at(LPARAM point) {
  POINT pt{GET_X_LPARAM(point),GET_Y_LPARAM(point)};
  for (int i=0;i<int(hits.size());++i) if (PtInRect(&hits[i].bounds,pt)) return i;
  return -1;
}
void SettingsView::activate(Hit h) {
  if (h.id<0) select(h.value);
  else if (h.id==int(P::Count)) SendMessageW(GetParent(window),captureKey,h.value,0);
  else SendMessageW(GetParent(window),changePreference,h.id,h.value);
  refresh();
}
void SettingsView::paint() {
  PAINTSTRUCT ps{};
  auto dc=BeginPaint(window,&ps);
  RECT client{};
  GetClientRect(window,&client);
  auto px=[&](int x){return MulDiv(x,dpi,96);};
  int w=MulDiv(client.right,96,dpi),h=MulDiv(client.bottom,96,dpi);
  int side=std::clamp(w/5,140,196);
  auto rect=[&](int x,int y,int width,int height){return RECT{px(x),px(y),px(x+width),px(y+height)};};
  auto box=[&](RECT r,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  };
  auto text=[&](RECT r,const std::wstring& s,HFONT f,COLORREF color,UINT align=DT_LEFT) {
    auto old=SelectObject(dc,f);
    SetTextColor(dc,color);
    SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s.c_str(),-1,&r,align|DT_NOPREFIX|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
    SelectObject(dc,old);
  };
  auto hit=[&](RECT r,int id,int value) {
    hits.push_back({r,id,value});
    return int(hits.size())-1==hover;
  };
  const auto gray=wallpaper.image ? RGB(49,70,63) : RGB(102,124,115);
  hits.clear();
  box(client,white);
  wallpaper.paint(dc,*prefs,window);
  box(rect(0,0,side,h),RGB(247,251,249));
  for (int i=0;i<int(sections.size());++i) {
    int y=6+46*i;
    auto r=rect(0,y,side,44);
    bool hot=hit(r,-1,i);
    if (i==section || hot) box(r,i==section ? RGB(220,242,231) : light);
    if (i==section) box(rect(0,y+7,3,30),green);
    text(rect(18,y,side-21,44),sections[i],font,i==section ? green : ink);
  }
  int x=side+26, y=12-scroll, span=w-x-22;
  box(rect(x,y+6,4,22),RGB(143,214,179));
  text(rect(x+15,y,span-15,34),sections[section],heading,ink);
  y+=49;
  const auto& p=*prefs;
  for (int i=int(boundaries[section]);i<int(boundaries[section+1]);++i) {
    auto id=P(i);
    auto& e=preferences[i];
    bool enabled=e.parent==P::Count || p[e.parent];
    auto color=enabled ? ink : RGB(164,176,172);
    int indent=e.parent==P::Count ? 0 : 22;
    if (id==P::WallpaperOpacity && !wallpaper.image) continue;
    if (id==P::Wallpaper) {
      y+=6;
      text(rect(x,y,span,28),e.label,small,gray);
      y+=31;
      auto pick=rect(x,y,110,36);
      bool hot=!importing && hit(pick,i,0);
      box(pick,hot ? RGB(18,130,88) : green);
      text(pick,importing ? L"导入中…" : wallpaper.image ? L"更换图片" : L"导入图片",font,white,DT_CENTER);
      int offset=120;
      if (wallpaper.image || importing || !wallpaperError.empty()) {
        auto reset=rect(x+offset,y,110,36);
        box(reset,hit(reset,i,1)?RGB(212,239,224):light);
        text(reset,importing ? L"取消" : L"恢复默认",font,green,DT_CENTER);
        offset+=120;
      }
      if (span-offset>=180) text(rect(x+offset+6,y,span-offset-6,36),L"JPG / PNG / BMP · 最大 32 MB",small,gray);
      y+=46;
      if (!wallpaperError.empty()) {
        text(rect(x,y,span,30),wallpaperError,small,RGB(166,65,29));
        y+=30;
      }
    } else if (lyricScale(id) || lyricColor(id)) {
      text(rect(x,y,120,38),e.label,font,ink);
      int start=x+std::min(144,span-150);
      auto button=[&](int dx,int width,const std::wstring& caption,int value) {
        auto r=rect(start+dx,y+3,width,32);
        box(r,hit(r,i,value)?RGB(212,239,224):light);
        text(r,caption,font,green,DT_CENTER);
      };
      if (lyricScale(id)) {
        button(0,34,L"−",std::max(lyricMin(id),p[id]-lyricStep(id)));
        text(rect(start+35,y,76,38),std::to_wstring(p[id])+(id==P::Opacity ? L"%" : L" px"),font,ink,DT_CENTER);
        button(112,34,L"+",std::min(lyricMax(id),p[id]+lyricStep(id)));
      } else {
        auto c=p[id];
        wchar_t hex[12]{};
        swprintf(hex,12,L"#%02X%02X%02X",GetRValue(c),GetGValue(c),GetBValue(c));
        auto r=rect(start,y+3,146,32);
        box(r,hit(r,i,-1)?RGB(212,239,224):light);
        box(rect(start+9,y+8,22,22),gray);
        box(rect(start+10,y+9,20,20),c);
        text(rect(start+40,y,103,38),hex,font,ink);
      }
      if (span>=370) button(160,60,L"默认",e.initial);
      y+=44;
    } else if (!e.choices.empty() || id==P::Font || id==P::Directory || id==P::LogDirectory || id==P::Timer) {
      y+=6;
      text(rect(x,y,span,28),e.label,small,gray);
      if (id==P::LogDirectory && logError) {
        y+=28;
        text(rect(x,y,span,28),L"写入失败，请检查目录权限或磁盘空间",small,RGB(177,87,40));
      }
      y+=31;
      if (e.choices.empty()) {
        std::wstring title;
        if (id==P::Font) title=p.font.empty() ? L"默认字体" : p.font;
        if (id==P::Directory) title=p.dir.empty() ? L"首次下载时选择目录" : p.dir;
        if (id==P::LogDirectory) {
          title=p.logDir.empty() ? L"默认 · %TEMP%" : p.logDir;
          if (!p.logDir.empty()) {
            auto reset=rect(x+span-104,y-31,104,28);
            if (hit(reset,i,1)) box(reset,light);
            text(reset,L"恢复默认",small,green,DT_CENTER);
          }
        }
        if (id==P::Timer) {
          auto now=GetTickCount64();
          title=deadline>now ? std::to_wstring((deadline-now+59999)/60000)+L" 分钟后暂停" : L"未开启";
        }
        int width=(id==P::Directory || id==P::LogDirectory) ? span : std::min(span,310);
        auto r=rect(x,y,width,36);
        box(r,hit(r,i,0)?RGB(212,239,224):light);
        text(rect(x+11,y,width-82,36),title,font,ink,DT_PATH_ELLIPSIS);
        text(rect(x+width-68,y,58,36),id==P::Timer ? L"设置" : L"更改",font,green,DT_CENTER);
      } else {
        int dx=0;
        for (int j=0;j<int(e.choices.size());++j) {
          auto label=e.choices[j];
          SIZE size{};
          auto old=SelectObject(dc,font);
          GetTextExtentPoint32W(dc,label,lstrlenW(label),&size);
          SelectObject(dc,old);
          int width=std::max(45,MulDiv(size.cx,96,dpi)+28);
          if (dx && dx+width>span) {dx=0;y+=40;}
          auto r=rect(x+dx,y,width,34);
          bool selected=p[id]==j;
          bool hot=enabled && hit(r,i,j);
          box(r,selected && enabled ? green : hot ? RGB(215,240,226) : light);
          text(r,label,font,selected && enabled ? white : color,DT_CENTER);
          dx+=width+6;
        }
      }
      y+=52;
    } else {
      auto r=rect(x-5,y,span+5,38);
      if (enabled && hit(r,i,!p[id])) box(r,hoverColor);
      auto mark=rect(x+indent,y+10,18,18);
      box(mark,!enabled ? RGB(208,219,214) : p[id] ? green : RGB(158,181,170));
      if (p[id]) text(mark,L"✓",font,white,DT_CENTER);
      else { InflateRect(&mark,-px(1),-px(1)); box(mark,white); }
      text(rect(x+indent+29,y,span-indent-29,38),e.label,font,color);
      y+=38;
    }
    if (id==P::LogDuration) {
      text(rect(x,y,span,28),L"切歌、停止或退出时保存时长。仅记时长时不写歌名。",small,gray);
      y+=30;
    }
    if (id==P::LocalKeys || id==P::GlobalKeys) {
      int base=id==P::GlobalKeys ? int(Action::Count) : 0;
      int cols=std::clamp(span/190,1,3);
      int width=span/cols;
      text(rect(x,y,span,30),L"点击录入组合键，Delete 清除，Esc 取消",small,gray);
      y+=37;
      for (int j=0;j<int(Action::Count);++j) {
        int left=x+j%cols*width;
        if (j && j%cols==0) y+=74;
        bool bad=base && conflicts[j];
        text(rect(left,y,width-8,25),std::wstring(bindings[j].name)+(bad?L" · 冲突":L""),small,bad?RGB(177,87,40):gray);
        auto r=rect(left,y+27,width-14,34);
        bool hot=p[id] && hit(r,int(P::Count),base+j);
        box(r,hot || capture==base+j ? RGB(211,238,225):light);
        auto key=p.keys[base+j];
        text(rect(left+9,y+27,width-30,34),capture==base+j?L"请按键…":keyText(key),font,
             p[id] && (key || capture==base+j) ? green : RGB(158,176,167));
      }
      y+=88;
    }
  }
  if (GetFocus()==window && focus>=0 && focus<int(hits.size())) DrawFocusRect(dc,&hits[focus].bounds);
  EndPaint(window,&ps);
  int extent=y+scroll+18;
  limit=std::max(0,extent-h);
  SCROLLINFO si{sizeof(si),SIF_RANGE|SIF_PAGE|SIF_POS,0,extent-1,UINT(h),scroll,0};
  SetScrollInfo(window,SB_VERT,&si,TRUE);
  if (scroll>limit) move(limit);
}
LRESULT CALLBACK SettingsView::proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  if (msg==WM_NCCREATE) SetWindowLongPtrW(h,GWLP_USERDATA,
    reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
  auto self=reinterpret_cast<SettingsView*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if (!self) return DefWindowProcW(h,msg,wp,lp);
  auto& s=*self;
  switch (msg) {
    case WM_SIZE: case WM_SETFOCUS: case WM_KILLFOCUS: s.refresh(); break;
    case WM_PAINT: s.paint(); return 0;
    case WM_MOUSEWHEEL: s.move(s.scroll-MulDiv(GET_WHEEL_DELTA_WPARAM(wp),92,120)); return 0;
    case WM_VSCROLL: {
      SCROLLINFO info{sizeof(info),SIF_ALL,0,0,0,0,0};
      GetScrollInfo(h,SB_VERT,&info);
      switch (LOWORD(wp)) {
        case SB_LINEDOWN: s.move(s.scroll+38); break;
        case SB_LINEUP: s.move(s.scroll-38); break;
        case SB_PAGEDOWN: s.move(s.scroll+int(info.nPage)); break;
        case SB_PAGEUP: s.move(s.scroll-int(info.nPage)); break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: s.move(info.nTrackPos); break;
      }
      return 0;
    }
    case WM_MOUSEMOVE: case WM_MOUSELEAVE: {
      int at=msg==WM_MOUSEMOVE ? s.at(lp) : -1;
      if (at!=s.hover) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,h,0};
        TrackMouseEvent(&track);
        s.hover=at;
        s.refresh();
      }
      if (at>=0) SetCursor(LoadCursorW(nullptr,IDC_HAND));
      return 0;
    }
    case WM_LBUTTONUP: {
      SetFocus(h);
      int i=s.at(lp);
      if (i>=0) s.activate(s.hits[i]);
      return 0;
    }
    case WM_KEYDOWN:
      if (s.hits.empty()) break;
      if (wp==VK_UP || wp==VK_DOWN) {
        s.focus=std::clamp(s.focus+(wp==VK_DOWN?1:-1),0,int(s.hits.size())-1);
        RECT r=s.hits[s.focus].bounds,client{};
        GetClientRect(h,&client);
        s.move(s.scroll+MulDiv(std::min(0L,r.top)+std::max(0L,r.bottom-client.bottom),96,s.dpi));
      } else if ((wp==VK_RETURN || wp==VK_SPACE) && s.focus>=0 && s.focus<int(s.hits.size()))
        s.activate(s.hits[s.focus]);
      return 0;
  }
  return DefWindowProcW(h,msg,wp,lp);
}
}
