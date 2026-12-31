#include "playback_log.h"
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <fstream>

namespace lx::platform {
namespace {
std::string timestamp() {
  SYSTEMTIME time{};
  GetLocalTime(&time);
  char text[40]{};
  std::snprintf(text,sizeof(text),"%04u-%02u-%02u %02u:%02u:%02u.%03u",
    time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds);
  return text;
}
std::string singleLine(const std::string& title) {
  if (title.empty()) return "未知歌曲";
  // Bound the writer queue even for malformed tags. Keep UTF-8 codepoints whole.
  auto length=std::min<std::size_t>(title.size(),4096);
  while (length && length<title.size() && (title[length]&0xc0)==0x80) --length;
  auto line=title.substr(0,length);
  for (char& c:line) if (static_cast<unsigned char>(c)<32) c=' ';
  return line;
}
}
PlaybackLog::~PlaybackLog(){shutdown();}
void PlaybackLog::configure(std::filesystem::path directory,bool history,bool duration) {
  if (directory!=directory_ || history!=history_ || duration!=duration_) writeDuration();
  directory_=std::move(directory);
  history_=history;
  duration_=duration;
}
void PlaybackLog::sample(const std::string& title,std::uint64_t playedMs) {
  if (playedMs<=previous_) return;
  auto delta=playedMs-previous_;
  previous_=playedMs;
  if (history_ && !recorded_) {
    append(L"lx-music-history.log",timestamp()+"\t"+singleLine(title));
    recorded_=true;
  }
  if (duration_) {
    if (!durationMs_ && history_) durationTitle_=singleLine(title);
    durationMs_+=delta;
  }
}
void PlaybackLog::writeDuration() {
  if (!durationMs_) return;
  auto ms=static_cast<unsigned long long>(durationMs_);
  char duration[48]{};
  std::snprintf(duration,sizeof(duration),"%02llu:%02llu:%02llu.%03llu",
    ms/3600000,ms/60000%60,ms/1000%60,ms%1000);
  auto line=timestamp()+"\t"+duration;
  if (!durationTitle_.empty()) line+="\t"+durationTitle_;
  append(L"lx-music-duration.log",std::move(line));
  durationTitle_.clear();
  durationMs_=0;
}
void PlaybackLog::finish() {
  writeDuration();
  previous_=0;
  recorded_=false;
}
void PlaybackLog::append(const wchar_t* file,std::string line) {
  try {
    std::lock_guard lock(mutex_);
    if (directory_.empty() || queue_.size()>=256) {failed_=true;return;}
    if (!writer_.joinable()) {
      closing_=false;
      writer_=std::thread(&PlaybackLog::run,this);
    }
    queue_.push_back({directory_/file,std::move(line)});
    ready_.notify_one();
  } catch (const std::exception&) {failed_=true;}
}
void PlaybackLog::run() {
  for (;;) {
    std::unique_lock lock(mutex_);
    ready_.wait(lock,[&]{return closing_ || !queue_.empty();});
    if (queue_.empty()) return;
    auto entry=std::move(queue_.front());
    queue_.pop_front();
    lock.unlock();
    try {
      std::filesystem::create_directories(entry.path.parent_path());
      std::ofstream file(entry.path,std::ios::app|std::ios::binary);
      file<<entry.line<<"\r\n";
      file.close();
      if (!file) failed_=true;
    } catch (const std::exception&) {failed_=true;}
  }
}
void PlaybackLog::shutdown() {
  finish();
  if (!writer_.joinable()) return;
  {
    std::lock_guard lock(mutex_);
    closing_=true;
  }
  ready_.notify_one();
  writer_.join();
}
}
