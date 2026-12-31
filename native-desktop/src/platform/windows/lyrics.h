#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <filesystem>

namespace lx::platform {
struct Word { unsigned startMs,durationMs; size_t first,end; };
struct LyricLine {
  double first{};
  std::wstring second,translation,roman;
  std::vector<Word> words;
  std::wstring extra(bool translated,bool romanized,bool swap) const;
  size_t highlighted(double seconds) const;
};
using Lyrics=std::vector<LyricLine>;
struct LyricData {
  std::string original,translation,roman,karaoke;
  std::string serialize(bool translated,bool romanized,bool lx,bool gbk=false) const;
  Lyrics lines(bool words) const;
  void traditional();
};
LyricData unpackLyrics(std::string raw);
std::string embeddedLyrics(const std::filesystem::path& file);
bool tagDownload(const std::filesystem::path&,const std::string& lyrics,const std::string& png);
int lyricIndex(const Lyrics& lines,double elapsed);
}
