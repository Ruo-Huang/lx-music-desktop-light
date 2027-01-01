#include "now_playing.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include "online/service.h"
#include "storage/sqlite_compat.h"

namespace lx::platform {
namespace {
namespace fs=std::filesystem;
std::wstring wide(const std::string& s) {
  int n=MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),nullptr,0);
  std::wstring w(n,0);
  if(n) MultiByteToWideChar(CP_UTF8,0,s.data(),static_cast<int>(s.size()),w.data(),n);
  return w;
}
std::string encode(const std::string& s) {
  static constexpr char hex[]="0123456789ABCDEF";
  std::string out;
  for (unsigned char c:s) {
    if ((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' || c=='.' || c=='_')
      out+=char(c);
    else { out+='%'; out+=hex[c>>4]; out+=hex[c&15]; }
  }
  return out;
}
std::string get(const std::string& url,std::stop_token stop) {
  if (stop.stop_requested()) return {};
  auto response=online::request({url,"GET","","",5000},stop);
  return response.status==200 && !stop.stop_requested() ? std::move(response.body) : std::string{};
}
std::string field(const std::string& json,const char* path) {
  storage::SqliteCompat sql;
  std::string value;
  if (!json.empty() && sql.openLibrary(":memory:"))
    sql.execute("SELECT json_extract(?,?)",{json,path},[&](const auto& row){value=row.front();});
  return value;
}
std::string readSmall(const fs::path& path) {
  std::error_code ec;
  if (!fs::is_regular_file(path,ec) || fs::file_size(path,ec)>4*1024*1024) return {};
  std::ifstream file(path,std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(file),{});
}
CoverImage own(HBITMAP b) {
  return CoverImage(b,[](HBITMAP h){if (h) DeleteObject(h);});
}
CoverImage decode(const std::string& bytes) {
  if (bytes.empty() || bytes.size()>4*1024*1024) return {};
  auto stream=SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()),static_cast<UINT>(bytes.size()));
  if (!stream) return {};
  HBITMAP result{};
  {
    Gdiplus::Bitmap original(stream);
    auto w=original.GetWidth(),h=original.GetHeight();
    if (w && h && w<=4096 && h<=4096) {
      int edge=int(std::min({w,h,384u}));
      Gdiplus::Bitmap thumb(edge,edge);
      {
        Gdiplus::Graphics g(&thumb);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        int side=static_cast<int>(std::min(w,h));
        g.DrawImage(&original,Gdiplus::Rect(0,0,edge,edge),(w-side)/2,(h-side)/2,side,side,Gdiplus::UnitPixel);
      }
      thumb.GetHBITMAP(Gdiplus::Color(255,255,255),&result);
    }
  }
  stream->Release();
  return own(result);
}
CoverImage embedded(const fs::path& path) {
  HBITMAP image{};
  if (SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {
    IShellItemImageFactory* factory{};
    if (SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&factory)))) {
      factory->GetImage({384,384},SIIGBF_THUMBNAILONLY,&image);
      factory->Release();
    }
    CoUninitialize();
  }
  return own(image);
}
fs::path cacheDir() {
  PWSTR appData{};
  if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&appData))) return {};
  auto dir=fs::path(appData)/L"LX Music Native"/L"lyrics";
  CoTaskMemFree(appData);
  return dir;
}
 }
// Stage next to the destination so readers only ever see a complete file.
bool publishLyrics(const fs::path& path,const std::string& data,bool replace,std::stop_token stop) {
  GUID id{};
  wchar_t name[48]{};
  if (data.empty() || data.size()>MAXDWORD || stop.stop_requested() ||
      FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id,name,48)) return false;
  auto temp=path.parent_path()/(std::wstring(name)+L".part");
  auto file=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if (file==INVALID_HANDLE_VALUE) return false;
  DWORD n{};
  bool written=WriteFile(file,data.data(),DWORD(data.size()),&n,nullptr) && n==data.size();
  if (CloseHandle(file) && written && !stop.stop_requested() &&
      MoveFileExW(temp.c_str(),path.c_str(),replace ? MOVEFILE_REPLACE_EXISTING : 0)) return true;
  DeleteFileW(temp.c_str());
  return false;
}
std::string encodeCover(const CoverImage& image) {
  if (!image) return {};
  IStream* stream{};
  if (FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&stream))) return {};
  Gdiplus::Bitmap bmp(image.get(),nullptr);
  CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
  std::string data;
  STATSTG stat{};
  if (bmp.Save(stream,&png,nullptr)==Gdiplus::Ok && SUCCEEDED(stream->Stat(&stat,STATFLAG_NONAME))
      && stat.cbSize.QuadPart<=4*1024*1024) {
    data.resize(stat.cbSize.LowPart);
    ULONG read{};
    if (FAILED(stream->Seek({},STREAM_SEEK_SET,nullptr)) ||
        FAILED(stream->Read(data.data(),ULONG(data.size()),&read)) || read!=data.size()) data.clear();
  }
  stream->Release();
  return data;
}
CoverImage loadCover(const core::Track& song,bool allowNetwork,std::stop_token stop) {
  if (!song.filePath.empty()) {
    fs::path file=wide(song.filePath);
    if (auto image=embedded(file)) return image;
    for (auto ext:{L".jpg",L".png",L".jpeg"})
      if (auto image=decode(readSmall(fs::path(file).replace_extension(ext)))) return image;
    for (auto name:{L"cover.jpg",L"cover.png",L"folder.jpg"})
      if (auto image=decode(readSmall(file.parent_path()/name))) return image;
  }
  if (!allowNetwork || song.title.empty() || stop.stop_requested()) return {};
  // Imported lists may supply arbitrary URLs. Only fetch artwork from known CDNs.
  auto artwork=[&](std::string url)->CoverImage {
    if (url.starts_with("http://")) url.replace(0,4,"https");
    if (!url.starts_with("https://")) return {};
    auto host=url.substr(8,url.find('/',8)-8);
    if (host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")!=std::string::npos ||
        !(host.ends_with(".music.126.net") || host.ends_with(".mzstatic.com") ||
          host.ends_with(".gtimg.cn") || host.ends_with(".kugou.com"))) return {};
    return decode(get(url,stop));
  };
  if (!song.onlineJson.empty()) try {
    if (auto image=artwork(field(song.onlineJson,"$.meta.picUrl"))) return image;
  } catch (const std::exception&) {}
  auto terms=encode(song.title+(song.artist.empty()?"":" "+song.artist));
  try {
    std::string id;
    if (song.source=="wy") id=field(song.onlineJson,"$.meta.songId");
    if (id.empty()) {
      auto result=get("https://music.163.com/api/search/get/web?type=1&limit=1&offset=0&s="+terms,stop);
      id=field(result,"$.result.songs[0].id");
    }
    if (!id.empty() && id.find_first_not_of("0123456789")==std::string::npos) {
      auto meta=get("https://music.163.com/api/song/detail/?ids=%5B"+id+"%5D",stop);
      auto url=field(meta,"$.songs[0].album.picUrl");
      if (!url.empty()) {
        if (url.find('?')==url.npos) url+="?param=384y384";
        if (auto image=artwork(url)) return image;
      }
    }
  } catch (const std::exception&) {}
  auto json=get("https://itunes.apple.com/search?country=us&entity=song&limit=1&term="+terms,stop);
  return artwork(field(json,"$.results[0].artworkUrl100"));
}
LyricData lyricsFor(const core::Track& song,bool allowNetwork,bool refresh,std::stop_token stop,
                    online::SourceSession* session) {
  fs::path file=wide(song.filePath);
  if (!file.empty()) {
    auto local=unpackLyrics(readSmall(fs::path(file).replace_extension(L".lrc")));
    if (!local.lines(true).empty()) return local;
    local=unpackLyrics(embeddedLyrics(file));
    if (!local.lines(true).empty()) return local;
  }
  auto dir=cacheDir();
  auto key=file.empty()?wide(song.source+"|"+song.songId+"|"+song.title+"|"+song.artist):file.wstring();
  auto path=dir/(std::to_wstring(std::hash<std::wstring>{}(key))+L".lrc");
  std::error_code ec;
  if (!refresh && !dir.empty()) {
    auto saved=fs::last_write_time(path,ec);
    if (!ec && fs::file_time_type::clock::now()-saved<std::chrono::hours(720)) {
      auto cached=unpackLyrics(readSmall(path));
      if (!cached.lines(true).empty()) return cached;
    }
  }
  if (!allowNetwork || song.title.empty()) return {};
  if (session && !song.onlineJson.empty()) try {
    auto json=session->lyrics(song.onlineJson,[stop](const auto& r){return online::request(r,stop);},stop);
    LyricData rich{field(json,"$.lyric"),field(json,"$.tlyric"),field(json,"$.rlyric"),field(json,"$.lxlyric")};
    if (!rich.lines(true).empty()) {
      if (!dir.empty() && !stop.stop_requested()) {
        fs::create_directories(dir,ec);
        if (!ec) publishLyrics(path,rich.serialize(false,false,true),true,stop);
      }
      return rich;
    }
  } catch (const std::exception&) {}
  auto query="https://lrclib.net/api/get?artist_name="+encode(song.artist)+"&track_name="+encode(song.title);
  auto data=field(get(query,stop),"$.syncedLyrics");
  if (data.empty() && !stop.stop_requested()) {
    auto results=get("https://lrclib.net/api/search?track_name="+encode(song.title)+
                     (song.artist.empty()?"":"&artist_name="+encode(song.artist)),stop);
    data=field(results,"$[0].syncedLyrics");
  }
  auto parsed=unpackLyrics(data);
  if (!parsed.lines(false).empty() && !dir.empty() && !stop.stop_requested()) {
    fs::create_directories(dir,ec);
    if (!ec) publishLyrics(path,data,true,stop);
  }
  return parsed;
}
void clearLyricsCache() {
  auto dir=cacheDir();
  std::error_code ec;
  if (dir.empty()) return;
  for (const auto& entry:fs::directory_iterator(dir,ec))
    if (entry.path().extension()==L".lrc") fs::remove(entry.path(),ec);
}
}
