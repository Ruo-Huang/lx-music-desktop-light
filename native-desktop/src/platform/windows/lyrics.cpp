#include "lyrics.h"
#include <wincrypt.h>
#include <algorithm>
#include <cmath>
#include <sstream>
#include <charconv>
#include <fileref.h>
#include <tpropertymap.h>
#include <tvariant.h>


namespace lx::platform {
namespace {
std::wstring decodeText(const std::string& s) {
  UINT page=CP_UTF8;
  int n=MultiByteToWideChar(page,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
  if (!n) {
    page=936;
    n=MultiByteToWideChar(page,0,s.data(),int(s.size()),nullptr,0);
  }
  std::wstring result(n,0);
  if (n) MultiByteToWideChar(page,0,s.data(),int(s.size()),result.data(),n);
  return result;
}
std::string encodeText(const std::wstring& s,UINT page=CP_UTF8) {
  int n=WideCharToMultiByte(page,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);
  std::string result(n,0);
  if (n) WideCharToMultiByte(page,0,s.data(),int(s.size()),result.data(),n,nullptr,nullptr);
  return result;
}
std::string b64(const std::string& s,bool encode) {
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
LyricLine parseWords(const std::string& text) {
  LyricLine line;
  size_t pos=0;
  while (pos<text.size()) {
    auto at=text.find('<',pos);
    line.second+=decodeText(text.substr(pos,at-pos));
    if (at==text.npos) break;
    auto end=text.data()+text.size();
    unsigned start{},length{};
    auto a=std::from_chars(text.data()+at+1,end,start);
    if (a.ec==std::errc{} && a.ptr<end && *a.ptr==',') {
      auto b=std::from_chars(a.ptr+1,end,length);
      if (b.ec==std::errc{} && b.ptr<end && *b.ptr=='>') {
        if (!line.words.empty()) line.words.back().end=line.second.size();
        line.words.push_back({start,length,line.second.size(),0});
        pos=size_t(b.ptr+1-text.data());
        continue;
      }
    }
    line.second+=L'<';
    pos=at+1;
  }
  if (!line.words.empty()) line.words.back().end=line.second.size();
  return line;
}
Lyrics parse(const std::string& raw) {
  Lyrics lines;
  double offset=0;
  std::istringstream input(raw);
  std::string s;
  size_t budget=4*1024*1024;
  while (std::getline(input,s) && lines.size()<20000 && budget) {
    if (!s.empty() && s.back()=='\r') s.pop_back();
    if (s.starts_with("[offset:")) {
      try {offset=std::stoi(s.substr(8))/1000.;} catch (...) {}
      continue;
    }
    size_t pos=0;
    std::vector<double> times;
    while (pos<s.size() && s[pos]=='[' && times.size()<256) {
      auto end=s.find(']',pos);
      if (end==s.npos) break;
      auto stamp=s.substr(pos+1,end-pos-1);
      auto colon=stamp.find(':');
      if (colon!=s.npos) try {
        double sec=std::stod(stamp.substr(0,colon))*60.+std::stod(stamp.substr(colon+1));
        if (std::isfinite(sec) && sec>=0 && sec<1e7) times.push_back(sec);
      } catch (...) {}
      pos=end+1;
    }
    if (times.empty()) continue;
    auto line=parseWords(s.substr(pos,2048));
    auto cost=sizeof(LyricLine)+line.second.size()*2+line.words.size()*sizeof(Word);
    for (double t:times) {
      if (cost>budget || lines.size()>=20000) break;
      budget-=cost;
      line.first=std::max(0.,t);
      lines.push_back(line);
    }
  }
  for (auto& l:lines) l.first=std::max(0.,l.first-offset);
  std::stable_sort(lines.begin(),lines.end(),[](auto& a,auto& b){return a.first<b.first;});
  return lines;
}
}
LyricData unpackLyrics(std::string raw) {
  if (raw.starts_with("\xef\xbb\xbf")) raw.erase(0,3);
  LyricData data;
  raw=encodeText(decodeText(raw));
  auto at=raw.find("[awlrc:");
  if (at!=raw.npos) {
    auto end=raw.find(']',at);
    if (end!=raw.npos) {
      std::istringstream entries(raw.substr(at+7,end-at-7));
      std::string part;
      while (std::getline(entries,part,',')) {
        auto colon=part.find(':');
        if (colon==part.npos) continue;
        auto key=part.substr(0,colon);
        auto value=b64(part.substr(colon+1),false);
        if (key=="lrc") data.original=value;
        if (key=="tlrc") data.translation=value;
        if (key=="rlrc") data.roman=value;
        if (key=="awlrc") data.karaoke=value;
      }
      raw.erase(at,end-at+1);
    }
  }
  if (data.original.empty()) data.original=std::move(raw);
  return data;
}
void LyricData::traditional() {
  for (auto* part:{&original,&translation,&roman,&karaoke}) {
    if (part->empty()) continue;
    auto text=decodeText(*part);
    std::wstring mapped(text.size()*2,0);
    auto n=LCMapStringEx(L"zh-CN",LCMAP_TRADITIONAL_CHINESE,text.data(),int(text.size()),
                         mapped.data(),int(mapped.size()),nullptr,nullptr,0);
    if (n) *part=encodeText(mapped.substr(0,n));
  }
}
std::string LyricData::serialize(bool translated,bool romanized,bool lx,bool gbk) const {
  std::string result=original;
  if (translated && !translation.empty()) result+="\n\n"+translation;
  if (romanized && !roman.empty()) result+="\n\n"+roman;
  if (lx && (!translation.empty() || !roman.empty() || !karaoke.empty())) {
    result+="\n\n[awlrc:lrc:"+b64(original,true);
    if (!translation.empty()) result+=",tlrc:"+b64(translation,true);
    if (!roman.empty()) result+=",rlrc:"+b64(roman,true);
    if (!karaoke.empty()) result+=",awlrc:"+b64(karaoke,true);
    result+="]\n";
  }
  return gbk ? encodeText(decodeText(result),936) : result;
}
Lyrics LyricData::lines(bool words) const {
  auto raw=parse((words || original.empty()) && !karaoke.empty() ? karaoke : original);
  if (raw.empty() && words) raw=parse(original);
  Lyrics result;
  for (auto& l:raw) {
    if (!words) l.words.clear();
    if (!result.empty() && result.back().first==l.first) {
      auto& prev=result.back();
      if (prev.second.empty()) prev=std::move(l);
      else if (prev.second!=l.second) (prev.translation.empty() ? prev.translation : prev.roman)=l.second;
    } else result.push_back(std::move(l));
  }
  auto merge=[&](const std::string& text,auto member) {
    for (auto& extra:parse(text)) {
      auto it=std::lower_bound(result.begin(),result.end(),extra.first-.03,[](auto& l,double t){return l.first<t;});
      if (it!=result.end() && std::abs(it->first-extra.first)<.031) (*it).*member=std::move(extra.second);
    }
  };
  merge(translation,&LyricLine::translation);
  merge(roman,&LyricLine::roman);
  return result;
}
std::wstring LyricLine::extra(bool t,bool r,bool swap) const {
  std::wstring a=t ? translation : L"", b=r ? roman : L"";
  if (swap) a.swap(b);
  return a.empty() ? b : b.empty() ? a : a+L"  ·  "+b;
}
size_t LyricLine::highlighted(double seconds) const {
  auto elapsed=(seconds-first)*1000;
  size_t count=0;
  for (const auto& word:words) {
    if (elapsed<word.startMs) break;
    double amount=std::min(1.,(elapsed-word.startMs)/std::max(1u,word.durationMs));
    count=word.first+size_t(std::ceil((word.end-word.first)*amount));
    if (count<second.size() && count && IS_HIGH_SURROGATE(second[count-1])) ++count;
  }
  return count;
}
int lyricIndex(const Lyrics& lines,double elapsed) {
  return int(std::upper_bound(lines.begin(),lines.end(),elapsed,
    [](double sec,const auto& line){return sec<line.first;})-lines.begin())-1;
}
std::string embeddedLyrics(const std::filesystem::path& path) {
  TagLib::FileRef file(path.c_str(),false);
  if (file.isNull()) return {};
  auto tags=file.properties();
  auto values=tags.value("LYRICS");
  if (values.isEmpty() || values.front().size()>4*1024*1024) return {};
  return values.front().to8Bit(true);
}
bool tagDownload(const std::filesystem::path& path,const std::string& lyrics,const std::string& png) {
  if (lyrics.empty() && png.empty()) return true;
  TagLib::FileRef file(path.c_str(),false);
  if (file.isNull()) return false;
  bool ok=true;
  if (!lyrics.empty()) {
    auto properties=file.properties();
    properties.replace("LYRICS",TagLib::String(lyrics,TagLib::String::UTF8));
    if (file.setProperties(properties).contains("LYRICS")) ok=false;
  }
  if (!png.empty()) {
    TagLib::VariantMap cover;
    cover["data"]=TagLib::ByteVector(png.data(),unsigned(png.size()));
    cover["pictureType"]=TagLib::String("Front Cover");
    cover["mimeType"]=TagLib::String("image/png");
    if (!file.setComplexProperties("PICTURE",{cover})) ok=false;
  }
  if (!file.save()) throw std::runtime_error("音频标签保存失败");
  return ok;
}
}
