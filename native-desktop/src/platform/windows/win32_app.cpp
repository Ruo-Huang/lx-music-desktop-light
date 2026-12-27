#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include "../../audio/wav_player.h"
#include "../../storage/database_migration.h"
namespace {
std::vector<std::string> g_songs;
std::wstring wide(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L' ');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
LRESULT CALLBACK window_proc(HWND hwnd,UINT message,WPARAM wparam,LPARAM lparam){
 if(message==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(message==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);FillRect(dc,&r,(HBRUSH)(COLOR_WINDOW+1));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(32,32,36));HFONT font=CreateFontW(28,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");auto old=SelectObject(dc,font);TextOutW(dc,32,24,L"LX Music Native",15);SelectObject(dc,old);DeleteObject(font);TextOutW(dc,34,70,L"Windows 11 原生播放列表",18);EndPaint(hwnd,&ps);return 0;}
 return DefWindowProcW(hwnd,message,wparam,lparam);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show){
 HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\LXMusicNative.SingleInstance");if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(mutex)CloseHandle(mutex);return 0;}
 int argc=0;LPWSTR* args=CommandLineToArgvW(GetCommandLineW(),&argc);std::filesystem::path dbPath;std::filesystem::path wavPath;bool testAudio=false;
 if(args&&argc>1){std::wstring command=args[1];if(command==L"--test-db"&&argc>2)dbPath=args[2];else if(command==L"--test-audio"&&argc>2){wavPath=args[2];testAudio=true;}else if(command.size()>4)wavPath=args[1];}
 if(args)LocalFree(args);
 if(!dbPath.empty())g_songs=lx::storage::DatabaseMigration::playlistPreview(dbPath);
 const wchar_t* cls=L"LXMusicNativeWindow";WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=window_proc;wc.lpszClassName=cls;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);RegisterClassW(&wc);
 std::wstring title=L"LX Music Native - Windows 11";if(!g_songs.empty())title+=L" ("+std::to_wstring(g_songs.size())+L" 首)";HWND hwnd=CreateWindowExW(0,cls,title.c_str(),WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1180,760,nullptr,nullptr,instance,nullptr);if(!hwnd){CloseHandle(mutex);return 1;}
 if(!g_songs.empty()){HWND list=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",nullptr,WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,24,110,1110,570,hwnd,nullptr,instance,nullptr);for(const auto& song:g_songs){auto w=wide(song);SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}}
 lx::audio::WavPlayer player;if(testAudio){wchar_t temp[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);std::string error;player.start(wavPath,&error,std::filesystem::path(temp)/L"lx-music-native-test.log");}
 ShowWindow(hwnd,show);UpdateWindow(hwnd);MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}player.stop();CloseHandle(mutex);return (int)msg.wParam;
}
#endif
