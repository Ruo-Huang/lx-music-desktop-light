#include "windows_shell.h"
#ifdef _WIN32
#include <algorithm>
namespace lx::platform {
LRESULT CALLBACK WindowsShell::lyricsProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  auto self=reinterpret_cast<WindowsShell*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if (msg==WM_NCCREATE) {
    auto create=reinterpret_cast<CREATESTRUCTW*>(lp);
    SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
  }
  if (msg==WM_NCHITTEST) return HTTRANSPARENT;
  if (msg==WM_PAINT) {
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(h,&ps);
    RECT rect{};GetClientRect(h,&rect);
    SetDCBrushColor(dc,RGB(24,43,38));
    FillRect(dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,RGB(223,255,240));
    auto font=CreateFontW(-MulDiv(23,GetDpiForWindow(h),96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
        DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
    auto old=SelectObject(dc,font);
    InflateRect(&rect,-16,0);
    DrawTextW(dc,self?self->lyricsText_.c_str():L"", -1,&rect,
        DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    SelectObject(dc,old);
    DeleteObject(font);
    EndPaint(h,&ps);
    return 0;
  }
  return DefWindowProcW(h,msg,wp,lp);
}
bool WindowsShell::initialize(HWND main){main_=main;const wchar_t* cls=L"LXMusicLyricsWindow";WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=lyricsProc;wc.lpszClassName=cls;wc.hbrBackground=nullptr;RegisterClassW(&wc);lyrics_=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,cls,L"LX Music Lyrics",WS_POPUP,0,0,1,1,nullptr,nullptr,wc.hInstance,this);SetLayeredWindowAttributes(lyrics_,0,220,LWA_ALPHA);tray_.cbSize=sizeof(tray_);tray_.hWnd=main_;tray_.uID=1;tray_.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;tray_.uCallbackMessage=WM_APP+20;tray_.hIcon=LoadIconW(nullptr,IDI_APPLICATION);lstrcpyW(tray_.szTip,L"LX Music Native");CoCreateInstance(CLSID_TaskbarList,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&taskbar_));if(taskbar_){taskbar_->HrInit();THUMBBUTTON buttons[3]{};buttons[0].dwMask=THB_FLAGS|THB_TOOLTIP;buttons[0].dwFlags=THBF_ENABLED;buttons[0].iId=1001;lstrcpyW(buttons[0].szTip,L"播放/暂停");buttons[1]=buttons[0];buttons[1].iId=1002;lstrcpyW(buttons[1].szTip,L"上一首");buttons[2]=buttons[0];buttons[2].iId=1003;lstrcpyW(buttons[2].szTip,L"下一首");taskbar_->ThumbBarAddButtons(main_,3,buttons);}return Shell_NotifyIconW(NIM_ADD,&tray_)!=FALSE;}
void WindowsShell::setLyrics(const std::wstring& text){lyricsText_=text.empty()?L"暂无歌词":text;if(lyrics_)InvalidateRect(lyrics_,nullptr,TRUE);}
void WindowsShell::setTaskbarProgress(unsigned long long completed,unsigned long long total,bool paused){if(!taskbar_)return;taskbar_->SetProgressState(main_,paused?TBPF_PAUSED:TBPF_NORMAL);if(total)taskbar_->SetProgressValue(main_,completed,total);}
void WindowsShell::toggleLyrics() {
  if (!lyrics_) return;
  if (lyricsVisible()) { ShowWindow(lyrics_,SW_HIDE);return; }
  MONITORINFO monitor{};
  monitor.cbSize=sizeof(monitor);
  if (!GetMonitorInfoW(MonitorFromWindow(main_,MONITOR_DEFAULTTONEAREST),&monitor)) return;
  auto area=monitor.rcWork;
  int dpi=GetDpiForWindow(main_);
  int w=std::min<int>(area.right-area.left-24,MulDiv(720,dpi,96));
  int h=MulDiv(58,dpi,96);
  SetWindowPos(lyrics_,HWND_TOPMOST,(area.left+area.right-w)/2,area.bottom-2*h,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}
void WindowsShell::shutdown(){if(lyrics_)DestroyWindow(lyrics_);if(taskbar_){taskbar_->Release();taskbar_=nullptr;}Shell_NotifyIconW(NIM_DELETE,&tray_);}
}
#endif
