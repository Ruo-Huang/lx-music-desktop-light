#include "windows_shell.h"
#ifdef _WIN32
#include "light_icon.h"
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
namespace {
constexpr COLORREF keyColor=RGB(1,2,3);
constexpr int toolCount=9;
int toolHeight(HWND h) {return MulDiv(38,GetDpiForWindow(h),96);}
int toolIndex(HWND h,POINT pt) {
  RECT r{};GetClientRect(h,&r);
  if (pt.x<0 || pt.x>=r.right || pt.y<0 || pt.y>=toolHeight(h)) return -1;
  return int(pt.x*toolCount/r.right);
}
}
void WindowsShell::toolbar(int index) {
  auto set=[&](P id,int value) { PostMessageW(main_,changePreference,int(id),value); };
  switch (index) {
    case 0: set(P::Desktop,0);break;
    case 1: set(P::Lock,1);break;
    case 2: case 3: set(P::LyricSize,prefs_[P::LyricSize]+(index==2?-2:2));break;
    case 4: case 6: set(P::Opacity,prefs_[P::Opacity]+(index==4?-5:5));break;
    case 5: set(P::Opacity,preferences[int(P::Opacity)].initial);break;
    case 7: set(P::Top,!prefs_[P::Top]);break;
    case 8: {
      auto menu=CreatePopupMenu();
      for (auto id:{P::Unsung,P::Sung,P::Shadow}) AppendMenuW(menu,MF_STRING,int(id),preferences[int(id)].label);
      POINT pt{};GetCursorPos(&pt);
      int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTALIGN,pt.x,pt.y,0,lyrics_,nullptr);
      DestroyMenu(menu);
      if (choice) set(P(choice),-1);
      break;
    }
  }
}
LRESULT CALLBACK WindowsShell::lyricsProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  if (msg==WM_NCCREATE) SetWindowLongPtrW(h,GWLP_USERDATA,
    reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
  auto self=reinterpret_cast<WindowsShell*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if (self) {
    if (msg==WM_NCHITTEST) {
      if (self->prefs_[P::Lock]) return HTTRANSPARENT;
      POINT pt{short(LOWORD(lp)),short(HIWORD(lp))}; ScreenToClient(h,&pt);
      return self->hover_ && toolIndex(h,pt)>=0 ? HTCLIENT : HTCAPTION;
    }
    if (msg==WM_SETCURSOR && LOWORD(lp)==HTCLIENT) {SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
    if (msg==WM_LBUTTONUP && self->hover_ && !self->prefs_[P::Lock]) {
      self->toolbar(toolIndex(h,{short(LOWORD(lp)),short(HIWORD(lp))}));
      return 0;
    }
    if (msg==WM_MOVING) { self->constrain(*reinterpret_cast<RECT*>(lp));return TRUE; }
    if (msg==WM_MOUSEMOVE && !self->prefs_[P::Lock] && !self->hover_) {
      self->hover_=true;
      InvalidateRect(h,nullptr,FALSE);
    }
    if (msg==WM_PAINT) {
      PAINTSTRUCT ps{};
      auto target=BeginPaint(h,&ps);
      self->paint(target);
      EndPaint(h,&ps);
      return 0;
    }
    if (msg==WM_PRINTCLIENT) {self->paint(reinterpret_cast<HDC>(wp));return 0;}
    if (msg==WM_CLOSE) { PostMessageW(self->main_,WM_APP+21,0,0);return 0; }
  }
  return DefWindowProcW(h,msg,wp,lp);
}
void WindowsShell::paint(HDC target) {
  RECT r{};GetClientRect(lyrics_,&r);
  auto dc=CreateCompatibleDC(target);
  auto surface=CreateCompatibleBitmap(target,r.right,r.bottom);
  auto original=SelectObject(dc,surface);
  auto px=[&](int n){return MulDiv(n,GetDpiForWindow(lyrics_),96);};
  auto fill=[&](RECT box,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&box,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
  };
  auto makeFont=[&](int n,bool bold) {
    return CreateFontW(-px(n),0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
      DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,
      prefs_.font.empty()?L"Microsoft YaHei UI":prefs_.font.c_str());
  };
  fill(r,hover_?RGB(42,54,51):keyColor);
  SetBkMode(dc,TRANSPARENT);
  int size=prefs_[P::LyricSize],sub=size*2/3;
  if (hover_) {
    std::wstring labels[]{L"×",L"锁定",L"A−",L"A+",L"更淡",std::to_wstring(prefs_[P::Opacity])+L"%",
                          L"更浓",prefs_[P::Top]?L"取消置顶":L"置顶",L"配色"};
    auto font=makeFont(14,true);
    auto old=SelectObject(dc,font);
    for (int i=0;i<toolCount;++i) {
      RECT box{r.right*i/toolCount,0,r.right*(i+1)/toolCount,toolHeight(lyrics_)};
      fill(box,RGB(21,33,30));
      SetTextColor(dc,i==5 || (i==7 && prefs_[P::Top])?RGB(119,234,180):RGB(255,255,255));
      DrawTextW(dc,labels[i].c_str(),-1,&box,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    }
    SelectObject(dc,old);DeleteObject(font);
  }
  auto color=[&](P id) {return prefs_[id]==int(keyColor)?RGB(1,2,4):COLORREF(prefs_[id]);};
  auto line=[&](const std::wstring& value,RECT box,int height,bool bold,bool current) {
    if (value.empty()) return;
    auto font=makeFont(height,bold);
    auto old=SelectObject(dc,font);
    bool single=!current || prefs_[P::SingleLine] || words_;
    UINT flags=DT_CENTER|DT_NOPREFIX|DT_END_ELLIPSIS|(single ? DT_SINGLELINE|DT_VCENTER : DT_WORDBREAK);
    if (!single) {
      auto measure=box;
      DrawTextW(dc,value.c_str(),-1,&measure,flags|DT_CALCRECT);
      box.top+=std::max(0L,box.bottom-measure.bottom)/2;
    }
    auto shadow=box;
    OffsetRect(&shadow,px(1),px(2));
    SetTextColor(dc,color(P::Shadow));
    DrawTextW(dc,value.c_str(),-1,&shadow,flags);
    SetTextColor(dc,color(P::Unsung));
    DrawTextW(dc,value.c_str(),-1,&box,flags);
    if (current && (words_ ? sung_>0 : progress_>0)) {
      SIZE full{},part{};
      GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&full);
      if (words_) GetTextExtentPoint32W(dc,value.c_str(),int(std::min(sung_,value.size())),&part);
      auto width=std::min(full.cx,box.right-box.left);
      int split=(box.left+box.right-width)/2+(words_?part.cx:MulDiv(width,progress_,1000));
      int saved=SaveDC(dc);
      IntersectClipRect(dc,box.left,box.top,split,box.bottom);
      SetTextColor(dc,color(P::Sung));
      DrawTextW(dc,value.c_str(),-1,&box,flags);
      RestoreDC(dc,saved);
    }
    SelectObject(dc,old); DeleteObject(font);
  };
  RECT body{px(10),toolHeight(lyrics_),r.right-px(10),r.bottom-px(4)};
  if (!next_.empty() && !prefs_[P::SingleLine]) {
    auto next=body;
    body.bottom-=px(size+8);
    next.top=body.bottom;
    line(next_,next,size*4/5,prefs_[P::BoldLine],false);
  }
  if (!extra_.empty()) {
    auto extra=body;
    body.bottom-=px(sub+8);
    extra.top=body.bottom;
    line(extra_,extra,sub,prefs_[P::BoldExtra],false);
  }
  line(text_,body,prefs_[P::DesktopZoom]?size:size*4/5,prefs_[words_?P::BoldWord:P::BoldLine],true);
  BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
  SelectObject(dc,original);DeleteObject(surface);DeleteDC(dc);
}
HWND WindowsShell::createLyrics(HWND main) {
  main_=main;
  const wchar_t* cls=L"LXMusicLyricsWindow";
  WNDCLASSW wc{};
  wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpfnWndProc=lyricsProc;
  wc.hIcon=lightIcon(GetSystemMetrics(SM_CXICON));
  wc.lpszClassName=cls;
  wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  RegisterClassW(&wc);
  lyrics_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls,L"LX Music Light · 桌面歌词",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,this);
  SetLayeredWindowAttributes(lyrics_,keyColor,220,LWA_COLORKEY|LWA_ALPHA);
  return lyrics_;
}
bool WindowsShell::initialize(HWND main) {
  createLyrics(main);
  tray_.cbSize=sizeof(tray_);
  tray_.hWnd=main_;
  tray_.uID=1;
  tray_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
  tray_.uCallbackMessage=WM_APP+20;
  tray_.hIcon=lightIcon(GetSystemMetrics(SM_CXSMICON));
  lstrcpyW(tray_.szTip,L"LX Music Light");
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
  int size=prefs[P::LyricSize];
  auto h=MulDiv(60+size*2/3+(prefs[P::SingleLine]?size+6:size*3+16),dpi,96);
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
  update(paused_);
}
void WindowsShell::update(bool paused) {
  paused_=paused;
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
  bool inside=PtInRect(&r,pt);
  bool hover=inside && !prefs_[P::Lock];
  if (hover_!=hover) {hover_=hover;InvalidateRect(lyrics_,nullptr,FALSE);}
  int alpha=MulDiv(prefs_[P::Opacity],255,100);
  if (prefs_[P::DimHover] && inside) alpha=alpha/3;
  else if (paused && prefs_[P::DimPaused]) alpha=alpha*3/5;
  if (alpha!=alpha_) SetLayeredWindowAttributes(lyrics_,keyColor,alpha_=alpha,LWA_COLORKEY|LWA_ALPHA);
}
void WindowsShell::setLyrics(const std::wstring& value,const std::wstring& extra,size_t sung,bool words,double progress,const std::wstring& next) {
  int fraction=words ? -1 : int(std::clamp(progress,0.,1.)*1000);
  if (value==text_ && extra==extra_ && words==words_ && sung==sung_ && next==next_ && fraction==progress_) return;
  progress_=fraction;
  next_=next;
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
