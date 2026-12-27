#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <shellapi.h>
#include "../../audio/wav_player.h"
#include "../../storage/database_migration.h"
#include <filesystem>
namespace {
LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
  if (message == WM_PAINT) { PAINTSTRUCT ps{}; HDC dc=BeginPaint(hwnd,&ps); RECT r{}; GetClientRect(hwnd,&r); FillRect(dc,&r,(HBRUSH)(COLOR_WINDOW+1)); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,RGB(32,32,36)); HFONT font=CreateFontW(28,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI"); auto old=SelectObject(dc,font); TextOutW(dc,32,28,L"LX Music Native",15); SelectObject(dc,old); DeleteObject(font); TextOutW(dc,34,78,L"原生 Windows 11 播放器核心已启动",16); TextOutW(dc,34,112,L"SQLite 兼容层与 WASAPI 输出已准备接入",19); EndPaint(hwnd,&ps); return 0; }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
  HANDLE instance_mutex=CreateMutexW(nullptr,TRUE,L"Local\\LXMusicNative.SingleInstance"); if(!instance_mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(instance_mutex)CloseHandle(instance_mutex);return 0;}
  const wchar_t* class_name=L"LXMusicNativeWindow"; WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=window_proc; wc.lpszClassName=class_name; wc.hCursor=LoadCursor(nullptr,IDC_ARROW); wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1); RegisterClassW(&wc);
  lx::audio::WavPlayer wavPlayer; int argCount=0; LPWSTR* args=CommandLineToArgvW(GetCommandLineW(),&argCount); if(args&&argCount>1){std::wstring command=args[1]; wchar_t tempPath[MAX_PATH]{}; GetTempPathW(MAX_PATH,tempPath); if(command==L"--test-db"&&argCount>2){auto report=lx::storage::DatabaseMigration::inspect(args[2]); auto out=std::filesystem::path(tempPath)/L"lx-music-native-db-report.json"; lx::storage::DatabaseMigration::writeJson(report,out);}else{std::wstring wavPath; bool testMode=false; if(command==L"--test-audio"&&argCount>2){wavPath=args[2];testMode=true;}else{wavPath=args[1];} std::string error; auto logPath=std::filesystem::path(tempPath)/L"lx-music-native-test.log"; wavPlayer.start(wavPath,&error,testMode?logPath:std::filesystem::path{});} LocalFree(args);}
  HWND hwnd=CreateWindowExW(0,class_name,L"LX Music Native - Windows 11",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1120,720,nullptr,nullptr,instance,nullptr); if(!hwnd){CloseHandle(instance_mutex);return 1;} ShowWindow(hwnd,show); UpdateWindow(hwnd); MSG msg{}; while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);} wavPlayer.stop(); CloseHandle(instance_mutex); return (int)msg.wParam;
}
#endif




