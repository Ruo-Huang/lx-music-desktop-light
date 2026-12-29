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
      Gdiplus::Bitmap thumb(144,144);
      {
        Gdiplus::Graphics g(&thumb);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        int side=static_cast<int>(std::min(w,h));
        g.DrawImage(&original,Gdiplus::Rect(0,0,144,144),(w-side)/2,(h-side)/2,side,side,Gdiplus::UnitPixel);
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
      factory->GetImage({144,144},SIIGBF_THUMBNAILONLY,&image);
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
Lyrics parseLyrics(std::string raw) {
  if (raw.starts_with("\xef\xbb\xbf")) raw.erase(0,3);
  Lyrics lyrics;
  double offset=0;
  std::istringstream lines(raw);
  std::string line;
  while (std::getline(lines,line)) {
    if (!line.empty() && line.back()=='\r') line.pop_back();
    if (line.starts_with("[offset:")) {
      try {offset=std::stoi(line.substr(8))/1000.;} catch (...) {}
      continue;
    }
    std::size_t start=0;
    std::vector<double> times;
    while (start<line.size() && line[start]=='[') {
      auto end=line.find(']',start);
      if (end==std::string::npos) break;
      auto stamp=line.substr(start+1,end-start-1);
      auto colon=stamp.find(':');
      if (colon!=std::string::npos) try {
        double sec=std::stod(stamp.substr(0,colon))*60.+std::stod(stamp.substr(colon+1));
        if (std::isfinite(sec)) times.push_back(sec);
      } catch (...) {}
      start=end+1;
    }
    if (times.empty()) continue;
    auto text=wide(line.substr(start,2048));
    for (double t:times) {
      if (lyrics.size()>=20000) break;
      lyrics.emplace_back(t,text);
    }
  }
  for (auto& line:lyrics) line.first=std::max(0.,line.first-offset);
  std::stable_sort(lyrics.begin(),lyrics.end(),[](const auto& a,const auto& b){return a.first<b.first;});
  return lyrics;
}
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
        if (url.find('?')==url.npos) url+="?param=180y180";
        if (auto image=artwork(url)) return image;
      }
    }
  } catch (const std::exception&) {}
  auto json=get("https://itunes.apple.com/search?country=us&entity=song&limit=1&term="+terms,stop);
  return artwork(field(json,"$.results[0].artworkUrl100"));
}
Lyrics lyricsFor(const core::Track& song,bool allowNetwork,bool refresh,std::stop_token stop) {
  fs::path file=wide(song.filePath);
  if (!file.empty()) {
    auto local=parseLyrics(readSmall(fs::path(file).replace_extension(L".lrc")));
    if (!local.empty()) return local;
  }
  auto dir=cacheDir();
  auto key=file.empty()?wide(song.source+"|"+song.songId+"|"+song.title+"|"+song.artist):file.wstring();
  auto path=dir/(std::to_wstring(std::hash<std::wstring>{}(key))+L".lrc");
  std::error_code ec;
  if (!refresh && !dir.empty()) {
    auto saved=fs::last_write_time(path,ec);
    if (!ec && fs::file_time_type::clock::now()-saved<std::chrono::hours(720)) {
      auto cached=parseLyrics(readSmall(path));
      if (!cached.empty()) return cached;
    }
  }
  if (!allowNetwork || song.title.empty()) return {};
  auto query="https://lrclib.net/api/get?artist_name="+encode(song.artist)+"&track_name="+encode(song.title);
  auto data=field(get(query,stop),"$.syncedLyrics");
  if (data.empty() && !stop.stop_requested()) {
    auto results=get("https://lrclib.net/api/search?track_name="+encode(song.title)+
                     (song.artist.empty()?"":"&artist_name="+encode(song.artist)),stop);
    data=field(results,"$[0].syncedLyrics");
  }
  auto parsed=parseLyrics(data);
  if (!parsed.empty() && !dir.empty() && !stop.stop_requested()) {
    fs::create_directories(dir,ec);
    if (!ec) std::ofstream(path,std::ios::binary|std::ios::trunc)<<data;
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
