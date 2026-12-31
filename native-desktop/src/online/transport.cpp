#include "service.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <objbase.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <memory>
#include <stdexcept>

namespace lx::online {
namespace fs=std::filesystem;
namespace {
using Clock=std::chrono::steady_clock;
std::wstring wide(const std::string& value) {
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),nullptr,0);
  std::wstring text(n,0);
  MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),int(value.size()),text.data(),n);
  return text;
}
std::string utf8(const std::wstring& value) {
  int n=WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),nullptr,0,nullptr,nullptr);
  std::string text(n,0);
  WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),text.data(),n,nullptr,nullptr);
  return text;
}
struct Url { std::wstring host, path; INTERNET_PORT port; bool secure; };
Url parse(const std::string& value) {
  if (value.empty() || value.size()>16384 || value.find_first_of("\\\r\n\t")!=std::string::npos ||
      value.find('\0')!=std::string::npos) throw std::runtime_error("音源地址无效");
  auto url=wide(value);
  URL_COMPONENTS c{};
  c.dwStructSize=sizeof(c);
  c.dwHostNameLength=c.dwUrlPathLength=c.dwExtraInfoLength=c.dwUserNameLength=c.dwPasswordLength=DWORD(-1);
  if (!WinHttpCrackUrl(url.c_str(),0,0,&c) || !c.dwHostNameLength ||
      (c.nScheme!=INTERNET_SCHEME_HTTPS && c.nScheme!=INTERNET_SCHEME_HTTP) ||
      c.dwUserNameLength || c.dwPasswordLength)
    throw std::runtime_error("音源只允许 HTTP 或 HTTPS 地址");
  std::wstring host(c.lpszHostName,c.dwHostNameLength);
  if (host.find(L'.')==std::wstring::npos || host.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ.-")!=std::wstring::npos)
    throw std::runtime_error("不允许音源访问本地主机");
  std::wstring path=c.dwUrlPathLength ? std::wstring(c.lpszUrlPath,c.dwUrlPathLength) : L"/";
  if (c.dwExtraInfoLength) path.append(c.lpszExtraInfo,c.dwExtraInfoLength);
  return {host,path,c.nPort,c.nScheme==INTERNET_SCHEME_HTTPS};
}
void checkHost(const std::wstring& host) {
  WSADATA wsa{};
  if (WSAStartup(MAKEWORD(2,2),&wsa)) throw std::runtime_error("网络初始化失败");
  struct Cleanup { ~Cleanup(){WSACleanup();} } cleanup;
  ADDRINFOW hints{},*result=nullptr;
  hints.ai_socktype=SOCK_STREAM;
  if (GetAddrInfoW(host.c_str(),nullptr,&hints,&result) || !result)
    throw std::runtime_error("无法解析平台或音源域名");
  std::unique_ptr<ADDRINFOW,decltype(&FreeAddrInfoW)> owned(result,FreeAddrInfoW);
  for (auto* item=result;item;item=item->ai_next) {
    if (item->ai_family==AF_INET) {
      auto a=ntohl(reinterpret_cast<sockaddr_in*>(item->ai_addr)->sin_addr.s_addr);
      if ((a>>24)!=0 && (a>>24)!=10 && (a>>24)!=127 && (a>>24)<224 && (a>>16)!=0xa9fe &&
          (a>>16)!=0xc0a8 && (a>>20)!=0xac1 && (a>>22)!=0x191) continue;
    } else if (item->ai_family==AF_INET6) {
      auto a=reinterpret_cast<sockaddr_in6*>(item->ai_addr)->sin6_addr;
      if ((a.s6_addr[0]&0xe0)==0x20) continue;
    }
    throw std::runtime_error("已阻止音源访问本地或内网地址");
  }
}
struct Close { void operator()(void* h) const { WinHttpCloseHandle(h); } };
using Handle=std::unique_ptr<void,Close>;
void require(bool ok) {
  if (!ok) throw std::runtime_error("网络请求失败，WinHTTP "+std::to_string(GetLastError()));
}
std::wstring header(HINTERNET req,DWORD kind) {
  DWORD size=0;
  WinHttpQueryHeaders(req,kind,nullptr,nullptr,&size,nullptr);
  if (size<2 || size>128*1024) return {};
  std::wstring text(size/sizeof(wchar_t),0);
  if (!WinHttpQueryHeaders(req,kind,nullptr,text.data(),&size,nullptr)) return {};
  text.resize(size/sizeof(wchar_t));
  return text;
}
Response perform(Request req,const Sink& sink,std::stop_token stop) {
  if (req.method!="GET" && req.method!="POST" && req.method!="HEAD")
    throw std::runtime_error("不支持此请求方法");
  if (req.body.size()>1024*1024 || req.headers.size()>16384 || req.headers.find('\0')!=std::string::npos)
    throw std::runtime_error("音源请求过大");
  auto session=Handle(WinHttpOpen(L"LX-Music-Native/2.12",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
  require(bool(session));
  int timeout=std::clamp(req.timeout,500,10000);
  WinHttpSetTimeouts(session.get(),timeout,timeout,timeout,timeout);
  auto until=Clock::now()+(sink ? std::chrono::seconds(900) : std::chrono::seconds(15));
  for (int redirects=0;redirects<=4;++redirects) {
    if (stop.stop_requested()) throw std::runtime_error("已取消");
    auto url=parse(req.url);
    checkHost(url.host);
    Handle connection(WinHttpConnect(session.get(),url.host.c_str(),url.port,0));
    require(bool(connection));
    Handle handle(WinHttpOpenRequest(connection.get(),wide(req.method).c_str(),url.path.c_str(),nullptr,
        WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,url.secure ? WINHTTP_FLAG_SECURE : 0));
    require(bool(handle));
    DWORD disable=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
    require(WinHttpSetOption(handle.get(),WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable)));
    DWORD decompress=WINHTTP_DECOMPRESSION_FLAG_GZIP|WINHTTP_DECOMPRESSION_FLAG_DEFLATE;
    if (!sink) WinHttpSetOption(handle.get(),WINHTTP_OPTION_DECOMPRESSION,&decompress,sizeof(decompress));
    auto headers=wide(req.headers);
    for (std::size_t pos=0;pos<headers.size();) {
      auto end=headers.find(L"\r\n",pos);
      auto line=headers.substr(pos,end-pos);
      auto colon=line.find(L':');
      if (!colon || colon==std::wstring::npos || line.find_first_of(L"\r\n")!=std::wstring::npos)
        throw std::runtime_error("音源请求头无效");
      auto name=line.substr(0,colon);
      if (name.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::wstring::npos)
        throw std::runtime_error("音源请求头无效");
      if (_wcsicmp(name.c_str(),L"Host") && _wcsicmp(name.c_str(),L"Content-Length") &&
          _wcsicmp(name.c_str(),L"Transfer-Encoding") && _wcsicmp(name.c_str(),L"Proxy-Authorization"))
        require(WinHttpAddRequestHeaders(handle.get(),line.c_str(),DWORD(-1),WINHTTP_ADDREQ_FLAG_REPLACE|WINHTTP_ADDREQ_FLAG_ADD));
      if (end==std::wstring::npos) break;
      pos=end+2;
    }
    auto length=static_cast<DWORD>(req.body.size());
    require(WinHttpSendRequest(handle.get(),nullptr,0,length ? req.body.data() : nullptr,length,length,0));
    require(WinHttpReceiveResponse(handle.get(),nullptr));
    DWORD status=0,size=sizeof(status);
    require(WinHttpQueryHeaders(handle.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
                                nullptr,&status,&size,nullptr));
    if (status==301 || status==302 || status==303 || status==307 || status==308) {
      auto location=utf8(header(handle.get(),WINHTTP_QUERY_LOCATION));
      if (location.starts_with('/') && !location.starts_with("//"))
        location=req.url.substr(0,req.url.find('/',req.url.find("://")+3))+location;
      auto next=parse(location);
      if (url.secure && !next.secure) throw std::runtime_error("已阻止不安全的重定向");
      if (next.host!=url.host || next.port!=url.port) {
        req.headers.clear();
        if (!req.body.empty() && (status==307 || status==308)) throw std::runtime_error("不允许跨站转发请求体");
      }
      if (status!=307 && status!=308) { req.method="GET"; req.body.clear(); }
      req.url=location;
      continue;
    }
    if (sink && status!=200) throw std::runtime_error("下载失败，HTTP "+std::to_string(status));
    const auto expected=sink ? header(handle.get(),WINHTTP_QUERY_CONTENT_LENGTH) : L"";
    std::uint64_t received=0;
    Response response{static_cast<int>(status),{},utf8(header(handle.get(),WINHTTP_QUERY_RAW_HEADERS_CRLF))};
    std::array<char,32768> chunk{};
    while (true) {
      if (stop.stop_requested()) throw std::runtime_error("已取消");
      if (Clock::now()>until) throw std::runtime_error("网络请求超时");
      DWORD got=0;
      require(WinHttpReadData(handle.get(),chunk.data(),DWORD(chunk.size()),&got));
      if (!got) break;
      if (sink) {
        received+=got;
        sink(chunk.data(),got);
      }
      else {
        if (response.body.size()+got>4*1024*1024) throw std::runtime_error("平台响应过大");
        response.body.append(chunk.data(),got);
      }
    }
    if (!expected.empty() && std::stoull(expected)!=received)
      throw std::runtime_error("下载中断，文件不完整");
    return response;
  }
  throw std::runtime_error("重定向次数过多");
}
std::wstring extension(const std::string& s) {
  if (s.starts_with("fLaC")) return L".flac";
  if (s.starts_with("RIFF") && s.substr(8,4)=="WAVE") return L".wav";
  if (s.starts_with("OggS")) return L".ogg";
  if (s.size()>8 && s.substr(4,4)=="ftyp") return L".m4a";
  if (s.starts_with("ID3")) return L".mp3";
  if (s.size()>=2 && static_cast<unsigned char>(s[0])==0xff && (s[1]&0xe0)==0xe0)
    return (s[1]&0x06) ? L".mp3" : L".aac";
  throw std::runtime_error("下载内容不是支持的音频格式");
}
}

void validateUrl(const std::string& url) { parse(url); }
void validateStream(const std::string& url) { checkHost(parse(url).host); }
Response request(const Request& req,std::stop_token stop) { return perform(req,{},stop); }
void transfer(const std::string& url,const Sink& sink,std::stop_token stop) {
  perform({url,"GET","","",10000},sink,stop);
}
std::wstring safeComponent(std::wstring name) {
  for (auto& c:name) if (c<32 || wcschr(L"\\/:*?\"<>|",c)) c=L'_';
  if (name.size()>120) name.resize(120);
  while (!name.empty() && (name.back()==L'.' || name.back()==L' ' || IS_HIGH_SURROGATE(name.back()))) name.pop_back();
  if (name.empty()) name=L"audio";
  auto base=name.substr(0,name.find(L'.'));
  CharUpperBuffW(base.data(),DWORD(base.size()));
  if (base==L"CON" || base==L"PRN" || base==L"AUX" || base==L"NUL" ||
      (base.size()==4 && (base.starts_with(L"COM") || base.starts_with(L"LPT")) && iswdigit(base[3])))
    name.insert(0,1,L'_');
  return name;
}
std::filesystem::path download(const std::string& url,const fs::path& directory,std::wstring name,
                              const Transfer& read,std::stop_token stop,bool skipExists,const BeforePublish& prepare) {
  validateUrl(url);
  name=safeComponent(std::move(name));
  if (skipExists) for (auto ext:{L".flac",L".mp3",L".m4a",L".wav",L".aac",L".ogg"})
    if (fs::exists(directory/(name+ext))) return {};
  fs::create_directories(directory);
  GUID id{};
  if (FAILED(CoCreateGuid(&id))) throw std::runtime_error("无法创建下载任务");
  wchar_t nonce[48]{};
  StringFromGUID2(id,nonce,48);
  auto temporary=directory/(std::wstring(nonce)+L".part");
  try {
    std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
    file.exceptions(std::ios::failbit|std::ios::badbit);
    std::string start;
    std::size_t bytes=0;
    read(url,[&](const char* block,std::size_t n) {
      if (stop.stop_requested()) throw std::runtime_error("已取消下载");
      if (n>512*1024*1024-bytes) throw std::runtime_error("文件超过 512 MiB");
      bytes+=n;
      if (start.size()<16) start.append(block,std::min(n,16-start.size()));
      file.write(block,n);
    });
    file.close();
    auto suffix=extension(start);
    if (stop.stop_requested()) throw std::runtime_error("已取消下载");
    if (prepare) {
      auto staged=temporary;
      staged+=suffix;
      fs::rename(temporary,staged);
      temporary=std::move(staged);
      prepare(temporary);
    }
    for (int n=0;n<1000;++n) {
      auto destination=directory/(name+(n ? L" ("+std::to_wstring(n)+L")" : L"")+suffix);
      if (stop.stop_requested()) throw std::runtime_error("已取消下载");
      if (MoveFileW(temporary.c_str(),destination.c_str())) return destination;
      if (GetLastError()!=ERROR_ALREADY_EXISTS && GetLastError()!=ERROR_FILE_EXISTS) break;
      if (skipExists) {fs::remove(temporary);return {};}
    }
    throw std::runtime_error("无法保存下载文件");
  } catch (...) {
    std::error_code ec;
    fs::remove(temporary,ec);
    throw;
  }
}
}
