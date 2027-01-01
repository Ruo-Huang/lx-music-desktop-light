#pragma once
#define LX_LIGHT_ICON 1

#ifndef RC_INVOKED
#include <windows.h>
namespace lx::platform {
inline HICON lightIcon(int size) {
  return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(LX_LIGHT_ICON),
                                        IMAGE_ICON,size,size,LR_SHARED));
}
}
#endif
