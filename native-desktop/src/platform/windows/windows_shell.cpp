#include "windows_shell.h"
#ifdef _WIN32
#include <algorithm>
namespace lx::platform {
namespace {
bool isFullscreen() {
  HWND front=GetForegroundWindow();
  if (!front || front==GetShellWindow() || front==GetDesktopWindow()) return false;
  MONITORINFO monitor{};
  monitor.cbSize=sizeof(monitor);
  RECT r{};
  if (!GetWindowRect(front,&r) || !GetMonitorInfoW(MonitorFromWindow(front,MONITOR_DEFAULTTONEAREST),&monitor))
    return false;
  auto area=monitor.rcMonitor;
  return r.left<=area.left && r.top<=area.top && r.right>=area.right && r.bottom>=area.bottom;
}
}
void WindowsShell::constrain(RECT& r) {
  if (!prefs_[P::Primary]) return;
  RECT area{};
  SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
  OffsetRect(&r,std::max(area.left-r.left,std::min(0L,area.right-r.right)),
                std::max(area.top-r.top,std::min(0L,area.bottom-r.bottom)));
}
LRESULT CALLBACK WindowsShell::lyricsProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  if (msg==WM_NCCREATE) SetWindowLongPtrW(h,GWLP_USERDATA,
    reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
  auto self=reinterpret_cast<WindowsShell*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if (self) {
    if (msg==WM_NCHITTEST) return self->prefs_[P::Lock]?HTTRANSPARENT:HTCAPTION;
    if (msg==WM_MOVING) { self->constrain(*reinterpret_cast<RECT*>(lp));return TRUE; }
    if (msg==WM_PAINT) { self->paint();return 0; }
    if (msg==WM_CLOSE) { PostMessageW(self->main_,WM_APP+21,0,0);return 0; }
  }
  return DefWindowProcW(h,msg,wp,lp);
}
void WindowsShell::paint() {
  PAINTSTRUCT ps{};
  auto dc=BeginPaint(lyrics_,&ps);
  RECT r{};
  GetClientRect(lyrics_,&r);
  SetDCBrushColor(dc,RGB(24,43,38));
  FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  SetBkMode(dc,TRANSPARENT);
  auto px=[&](int n){return MulDiv(n,GetDpiForWindow(lyrics_),96);};
  InflateRect(&r,-px(12),-px(4));
  auto line=[&](const std::wstring& value,RECT box,int size,bool bold,bool extra) {
    auto font=CreateFontW(-px(size),0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,
        prefs_.font.empty()?L"Microsoft YaHei UI":prefs_.font.c_str());
    auto old=SelectObject(dc,font);
    bool single=extra || prefs_[P::SingleLine] || words_;
    UINT flags=DT_CENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(single ? DT_SINGLELINE|DT_VCENTER : DT_WORDBREAK);
    if (!single) {
      auto measure=box;
      DrawTextW(dc,value.c_str(),-1,&measure,flags|DT_CALCRECT);
      box.top+=std::max(0L,box.bottom-measure.bottom)/2;
    }
    SetTextColor(dc,extra ? RGB(180,216,202) : RGB(239,252,246));
    DrawTextW(dc,value.c_str(),-1,&box,flags);
    if (!extra && sung_) {
      SIZE full{},part{};
      GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&full);
      GetTextExtentPoint32W(dc,value.c_str(),int(std::min(sung_,value.size())),&part);
      int saved=SaveDC(dc);
      IntersectClipRect(dc,box.left,box.top,std::max(box.left,(box.left+box.right-full.cx)/2)+part.cx,box.bottom);
      SetTextColor(dc,RGB(77,224,157));
      DrawTextW(dc,value.c_str(),-1,&box,flags);
      RestoreDC(dc,saved);
    }
    SelectObject(dc,old);
    DeleteObject(font);
  };
  if (!extra_.empty()) {
    auto extra=r;
    r.bottom-=px(24);
    extra.top=r.bottom;
    line(extra_,extra,16,prefs_[P::BoldExtra],true);
  }
  line(text_,r,prefs_[P::DesktopZoom]?25:20,prefs_[words_?P::BoldWord:P::BoldLine],false);
  EndPaint(lyrics_,&ps);
}
bool WindowsShell::initialize(HWND main) {
  main_=main;
  const wchar_t* cls=L"LXMusicLyricsWindow";
  WNDCLASSW wc{};
  wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpfnWndProc=lyricsProc;
  wc.lpszClassName=cls;
  wc.hbrBackground=nullptr;
  RegisterClassW(&wc);
  lyrics_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls,L"LX Music Lyrics",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,this);
  SetLayeredWindowAttributes(lyrics_,0,220,LWA_ALPHA);
  tray_.cbSize=sizeof(tray_);
  tray_.hWnd=main_;
  tray_.uID=1;
  tray_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
  tray_.uCallbackMessage=WM_APP+20;
  tray_.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
  lstrcpyW(tray_.szTip,L"LX Music Native");
  CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&taskbar_));
  if(taskbar_){taskbar_->HrInit();
  THUMBBUTTON buttons[3]{};
  buttons[0].dwMask=THB_FLAGS|THB_TOOLTIP;
  buttons[0].dwFlags=THBF_ENABLED;
  buttons[0].iId=1001;
  lstrcpyW(buttons[0].szTip,L"播放/暂停");
  buttons[1]=buttons[0];
  buttons[1].iId=1002;
  lstrcpyW(buttons[1].szTip,L"上一首");
  buttons[2]=buttons[0];
  buttons[2].iId=1003;
  lstrcpyW(buttons[2].szTip,L"下一首");
  taskbar_->ThumbBarAddButtons(main_,3,buttons);
  }
  trayAdded_=Shell_NotifyIconW(NIM_ADD,&tray_)!=FALSE;
  return trayAdded_;
}
void WindowsShell::apply(const Preferences& prefs) {
  prefs_=prefs;
  if (!lyrics_) return;
  auto ex=GetWindowLongPtrW(lyrics_,GWL_EXSTYLE);
  ex&=~(WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_APPWINDOW);
  if (prefs[P::Lock]) ex|=WS_EX_TRANSPARENT;
  ex|=prefs[P::LyricProgress]?WS_EX_APPWINDOW:WS_EX_TOOLWINDOW;
  if (ex!=GetWindowLongPtrW(lyrics_,GWL_EXSTYLE)) {
    ShowWindow(lyrics_,SW_HIDE);
    SetWindowLongPtrW(lyrics_,GWL_EXSTYLE,ex);
  }
  RECT work{},r{};
  SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  GetWindowRect(lyrics_,&r);
  auto dpi=GetDpiForWindow(main_);
  auto w=std::min<LONG>(work.right-work.left-24,MulDiv(780,dpi,96));
  auto h=MulDiv(prefs[P::SingleLine]?72:98,dpi,96);
  if (!positioned_) {
    r.left=(work.left+work.right-w)/2;
    r.top=work.bottom-h-MulDiv(60,dpi,96);
    positioned_=true;
  }
  r.right=r.left+w;
  r.bottom=r.top+h;
  constrain(r);
  SetWindowPos(lyrics_,prefs[P::Top]?HWND_TOPMOST:HWND_NOTOPMOST,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_FRAMECHANGED);
  InvalidateRect(lyrics_,nullptr,FALSE);
  update(false);
}
void WindowsShell::update(bool paused) {
  if (!lyrics_) return;
  bool show=prefs_[P::Desktop] && !(prefs_[P::HideFull] && isFullscreen());
  if (bool(IsWindowVisible(lyrics_))!=show) ShowWindow(lyrics_,show ? SW_SHOWNOACTIVATE:SW_HIDE);
  if (!show) return;
  if (prefs_[P::Top] && prefs_[P::RefreshTop] && GetTickCount64()-lastTop_>2000) {
    SetWindowPos(lyrics_,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    lastTop_=GetTickCount64();
  }
  POINT pt{};RECT r{};
  GetCursorPos(&pt);GetWindowRect(lyrics_,&r);
  int alpha=prefs_[P::DimHover] && PtInRect(&r,pt) ? 72 : paused && prefs_[P::DimPaused] ? 130 : 222;
  if (alpha!=alpha_) SetLayeredWindowAttributes(lyrics_,0,alpha_=alpha,LWA_ALPHA);
}
void WindowsShell::setLyrics(const std::wstring& value,const std::wstring& extra,size_t sung,bool words) {
  if (value==text_ && extra==extra_ && words==words_ && sung==sung_) return;
  text_=value;
  extra_=extra;
  sung_=sung;
  words_=words;
  if (lyrics_) InvalidateRect(lyrics_,nullptr,FALSE);
}
void WindowsShell::setTaskbarProgress(uint64_t pos,uint64_t total,bool paused,double line) {
  if (!taskbar_) return;
  auto apply=[&](HWND h,uint64_t value,uint64_t count) {
    taskbar_->SetProgressState(h,!count?TBPF_NOPROGRESS:paused?TBPF_PAUSED:TBPF_NORMAL);
    if (count) taskbar_->SetProgressValue(h,std::min(value,count),count);
  };
  apply(main_,pos,prefs_[P::Progress]?total:0);
  if (prefs_[P::LyricProgress] && IsWindowVisible(lyrics_))
    apply(lyrics_,uint64_t(std::clamp(line,0.,1.)*1000),line<0?0:1000);
}
void WindowsShell::shutdown() {
  if (lyrics_) DestroyWindow(lyrics_);
  if (taskbar_) taskbar_->Release();
  if (trayAdded_) Shell_NotifyIconW(NIM_DELETE,&tray_);
  lyrics_=nullptr;
  taskbar_=nullptr;
  trayAdded_=false;
}
}
#endif
