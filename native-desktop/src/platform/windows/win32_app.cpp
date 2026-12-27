#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include "../../audio/wav_player.h"
#include "../../storage/database_migration.h"
namespace {
std::vector<std::string> allSongs, visibleSongs; HWND listBox=nullptr, searchBox=nullptr, countLabel=nullptr; HFONT uiFont=nullptr;
std::wstring toWide(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L' ');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
void refreshList(){if(!listBox)return;SendMessageW(listBox,LB_RESETCONTENT,0,0);for(std::size_t i=0;i<visibleSongs.size();++i)SendMessageW(listBox,LB_ADDSTRING,0,0);if(countLabel){std::wstring t=std::to_wstring(visibleSongs.size())+L" 首歌曲";SetWindowTextW(countLabel,t.c_str());}InvalidateRect(listBox,nullptr,FALSE);}
void applySearch(){wchar_t text[256]{};GetWindowTextW(searchBox,text,256);std::wstring q(text);std::transform(q.begin(),q.end(),q.begin(),::towlower);visibleSongs.clear();for(const auto& song:allSongs){auto w=toWide(song);auto lower=w;std::transform(lower.begin(),lower.end(),lower.begin(),::towlower);if(q.empty()||lower.find(q)!=std::wstring::npos)visibleSongs.push_back(song);}refreshList();}
void drawText(HDC dc,int x,int y,const wchar_t* text,COLORREF color){SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);TextOutW(dc,x,y,text,(int)wcslen(text));}
LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==searchBox&&HIWORD(wp)==EN_CHANGE){applySearch();return 0;}
 if(msg==WM_SIZE){RECT r{};GetClientRect(hwnd,&r);int left=230;int bottom=76; if(searchBox)MoveWindow(searchBox,left+20,18,460,32,TRUE); if(countLabel)MoveWindow(countLabel,left+520,24,180,24,TRUE); if(listBox)MoveWindow(listBox,left,64,r.right-left-28,r.bottom-64-bottom,TRUE); return 0;}
 if(msg==WM_MEASUREITEM){reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=42;return TRUE;}
 if(msg==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d->hwndItem==listBox&&d->itemID<visibleSongs.size()){COLORREF bg=(d->itemState&ODS_SELECTED)?RGB(75,92,116):((d->itemID%2)?RGB(36,39,46):RGB(31,34,40));HBRUSH brush=CreateSolidBrush(bg);FillRect(d->hDC,&d->rcItem,brush);DeleteObject(brush);auto old=SelectObject(d->hDC,uiFont);drawText(d->hDC,d->rcItem.left+16,d->rcItem.top+12,toWide(visibleSongs[d->itemID]).c_str(),(d->itemState&ODS_SELECTED)?RGB(255,255,255):RGB(220,224,230));SelectObject(d->hDC,old);return TRUE;}return FALSE;}
 if(msg==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);HBRUSH b=CreateSolidBrush(RGB(31,34,40));FillRect(dc,&r,b);DeleteObject(b);auto old=SelectObject(dc,uiFont);drawText(dc,24,20,L"LX Music",RGB(245,166,35));drawText(dc,24,72,L"我的音乐",RGB(230,232,236));drawText(dc,24,114,L"本地音乐",RGB(230,232,236));drawText(dc,24,156,L"播放列表",RGB(230,232,236));drawText(dc,255,r.bottom-46,L"上一首     播放 / 暂停     下一首        音量",RGB(225,228,234));SelectObject(dc,old);EndPaint(hwnd,&ps);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show){HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\LXMusicNative.SingleInstance");if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(mutex)CloseHandle(mutex);return 0;}int argc=0;LPWSTR* args=CommandLineToArgvW(GetCommandLineW(),&argc);std::filesystem::path dbPath,wavPath;bool testAudio=false;if(args&&argc>1){std::wstring c=args[1];if(c==L"--test-db"&&argc>2)dbPath=args[2];else if(c==L"--test-audio"&&argc>2){wavPath=args[2];testAudio=true;}}if(args)LocalFree(args);if(!dbPath.empty())allSongs=lx::storage::DatabaseMigration::playlistPreview(dbPath);visibleSongs=allSongs;const wchar_t* cls=L"LXMusicNativeWindow";WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=windowProc;wc.lpszClassName=cls;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=CreateSolidBrush(RGB(31,34,40));RegisterClassW(&wc);std::wstring title=L"LX Music Native - Windows 11";HWND hwnd=CreateWindowExW(0,cls,title.c_str(),WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1180,760,nullptr,nullptr,instance,nullptr);if(!hwnd){CloseHandle(mutex);return 1;}uiFont=CreateFontW(15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");searchBox=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,250,20,460,32,hwnd,nullptr,instance,nullptr);SendMessageW(searchBox,WM_SETFONT,(WPARAM)uiFont,TRUE);countLabel=CreateWindowExW(0,L"STATIC",L"0 首歌曲",WS_CHILD|WS_VISIBLE,730,28,160,24,hwnd,nullptr,instance,nullptr);SendMessageW(countLabel,WM_SETFONT,(WPARAM)uiFont,TRUE);listBox=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",nullptr,WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,230,70,920,590,hwnd,nullptr,instance,nullptr);SendMessageW(listBox,WM_SETFONT,(WPARAM)uiFont,TRUE);refreshList();lx::audio::WavPlayer player;if(testAudio){wchar_t temp[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);std::string error;player.start(wavPath,&error,std::filesystem::path(temp)/L"lx-music-native-test.log");}ShowWindow(hwnd,show);UpdateWindow(hwnd);MSG m{};while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}player.stop();if(uiFont)DeleteObject(uiFont);CloseHandle(mutex);return (int)m.wParam;}
#endif

