#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <shellapi.h>
namespace {
LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_DESTROY) { PostQuitMessage(0); return 0; }
  return DefWindowProcW(hwnd, message, wparam, lparam);
}
}
int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
  HANDLE instance_mutex = CreateMutexW(nullptr, TRUE, L"Local\\LXMusicNative.SingleInstance");
  if (!instance_mutex || GetLastError() == ERROR_ALREADY_EXISTS) { if (instance_mutex) CloseHandle(instance_mutex); return 0; }
  const wchar_t* class_name = L"LXMusicNativeWindow";
  WNDCLASSW wc{}; wc.hInstance=instance; wc.lpfnWndProc=window_proc; wc.lpszClassName=class_name; wc.hCursor=LoadCursor(nullptr, IDC_ARROW);
  RegisterClassW(&wc);
  HWND hwnd=CreateWindowExW(0,class_name,L"LX Music Native",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1100,720,nullptr,nullptr,instance,nullptr);
  if(!hwnd) return 1; ShowWindow(hwnd,show); UpdateWindow(hwnd);
  MSG msg{}; while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);} CloseHandle(instance_mutex); return static_cast<int>(msg.wParam);
}
#endif


