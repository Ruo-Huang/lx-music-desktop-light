#include "preferences.h"
#include <algorithm>

namespace lx::platform {
std::filesystem::path Preferences::logDirectory() const {
  if (!logDir.empty()) return logDir;
  std::error_code ec;
  auto path=std::filesystem::temp_directory_path(ec);
  return ec ? std::filesystem::path{} : path;
}
void Preferences::load(storage::PlaylistStore& db) {
  *this=Preferences{};
  auto parse=[](std::string text,int max,int& dest) {
    int value{};
    auto result=std::from_chars(text.data(),text.data()+text.size(),value);
    if (result.ec==std::errc{} && result.ptr==text.data()+text.size() && value>=0 && value<=max)
      dest=value;
  };
  for (int i=0;i<int(P::Count);++i) {
    const auto& e=preferences[i];
    if (!*e.key) continue;
    auto v=db.option(e.key);
    if (P(i)==P::Font || P(i)==P::Directory || P(i)==P::LogDirectory) {
      if (v.empty() || v.size()>131072 || v.find('\0')!=std::string::npos ||
          !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,v.data(),int(v.size()),nullptr,0)) continue;
      try {
        auto value=std::filesystem::path(reinterpret_cast<const char8_t*>(v.c_str())).wstring();
        if (P(i)==P::LogDirectory) {
          if (std::filesystem::path(value).is_absolute()) logDir=std::move(value);
        } else (P(i)==P::Font ? font : dir)=std::move(value);
      } catch (const std::filesystem::filesystem_error&) {
        // Keep the default for a damaged UTF-8 option.
      }
    } else if (P(i)==P::Quality) {
      auto it=std::find(qualities.begin(),qualities.end(),v);
      if (it!=qualities.end()) values[i]=int(it-qualities.begin());
    } else if (lyricScale(P(i))) {
      int n=0;
      parse(v,lyricMax(P(i)),n);
      if (n>=lyricMin(P(i))) values[i]=n;
    } else if (lyricColor(P(i))) parse(v,0xffffff,values[i]);
    else parse(v,e.choices.empty() ? 1 : int(e.choices.size())-1,values[i]);
  }
  for (int i=0;i<int(keys.size());++i) parse(db.option(keyName(i)),0xfff,keys[i]);
}
void Preferences::save(storage::PlaylistStore& db,P id) const {
  auto& e=preferences[int(id)];
  if (*e.key) db.setOption(e.key,id==P::Font ? storage::utf8Path(font) :
    id==P::LogDirectory ? storage::utf8Path(logDir) :
    id==P::Directory ? storage::utf8Path(dir) : id==P::Quality ? qualities[(*this)[id]] :
    std::to_string((*this)[id]));
}
}
