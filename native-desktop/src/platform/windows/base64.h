#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <string>

namespace lx::platform {
inline std::string b64(const std::string& s,bool encode) {
  DWORD count=0;
  if (encode) {
    auto data=reinterpret_cast<const BYTE*>(s.data());
    DWORD flags=CRYPT_STRING_BASE64|CRYPT_STRING_NOCRLF;
    if (!CryptBinaryToStringA(data,DWORD(s.size()),flags,nullptr,&count)) return {};
    std::string out(count,0);
    if (!CryptBinaryToStringA(data,DWORD(s.size()),flags,out.data(),&count)) return {};
    out.resize(count);
    return out;
  }
  if (!CryptStringToBinaryA(s.data(),DWORD(s.size()),CRYPT_STRING_BASE64,nullptr,&count,nullptr,nullptr)) return {};
  std::string out(count,0);
  if (!CryptStringToBinaryA(s.data(),DWORD(s.size()),CRYPT_STRING_BASE64,
      reinterpret_cast<BYTE*>(out.data()),&count,nullptr,nullptr)) return {};
  out.resize(count);
  return out;
}
}
