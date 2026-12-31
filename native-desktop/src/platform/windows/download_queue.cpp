#include "download_queue.h"
#include "now_playing.h"
#include <algorithm>

namespace lx::platform {
namespace fs=std::filesystem;
namespace {
std::wstring wide(const std::string& text) {
  auto n=MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),nullptr,0);
  std::wstring result(n,0);
  if (n) MultiByteToWideChar(CP_UTF8,0,text.data(),int(text.size()),result.data(),n);
  return result;
}
}
DownloadResult saveDownload(const DownloadRequest& request,std::stop_token stop,
                            const online::Fetch& fetch,const online::Transfer& transfer) {
  const auto& p=request.prefs;
  if (!p[P::Downloads] || p.dir.empty() || request.sources.empty()) throw std::runtime_error("请设置下载路径及音源");
  auto& song=request.song;
  auto title=wide(song.title),artist=wide(song.artist);
  auto name=p[P::Filename]==2 || artist.empty() ? title :
      p[P::Filename]==1 ? artist+L" - "+title : title+L" - "+artist;
  fs::path folder=p.dir;
  if (p[P::ByList]) {
    folder/=online::safeComponent(request.list);
    if (fs::exists(folder) && (GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT))
      throw std::runtime_error("下载子目录不能是目录链接");
  }
  DownloadResult result{song,{},{}};
  if (p[P::SkipExists]) for (auto ext:{L".mp3",L".flac",L".wav",L".aac",L".ogg",L".m4a"})
    if (fs::exists(folder/(online::safeComponent(name)+ext))) return result;
  for (const auto& session:request.sources) {
    if (stop.stop_requested()) throw std::runtime_error("已取消下载");
    LyricData lyrics;
    result.warning.clear();
    auto prepare=[&](const fs::path& staged) {
      std::string png,text;
      if (p[P::EmbedArt] && p[P::NetCover]) try {
        png=encodeCover(loadCover(song,true,stop));
      } catch (const std::exception&) {}
      if ((p[P::Embed] || p[P::Lrc]) && !stop.stop_requested()) try {
        lyrics=lyricsFor(song,p[P::NetLyrics],false,stop,session.get());
        if (p[P::Traditional]) lyrics.traditional();
        if (p[P::Embed]) text=lyrics.serialize(p[P::EmbedT],p[P::EmbedR],p[P::EmbedLX]);
      } catch (const std::exception&) {}
      if (stop.stop_requested()) throw std::runtime_error("已取消下载");
      if (!tagDownload(staged,text,png)) result.warning=L"该格式无法写入部分标签";
      if (p[P::Lrc] && lyrics.original.empty()) result.warning+=L" 未找到可保存的歌词";
    };
    try {
      auto resolved=session->resolve(song.onlineJson,qualities[p[P::Quality]],fetch,stop);
      result.path=online::download(resolved.url,folder,name,transfer,stop,p[P::SkipExists],prepare);
    } catch (const fs::filesystem_error&) {
      throw;
    } catch (const std::runtime_error&) {
      session->clearCache();
      if (stop.stop_requested() || !p[P::Fallback] || session==request.sources.back()) throw;
      continue;
    }
    if (!result.path.empty() && p[P::Lrc] && !lyrics.original.empty()) {
      auto data=lyrics.serialize(p[P::LrcT],p[P::LrcR],p[P::LrcLX],p[P::Encoding]==1);
      if (!publishLyrics(fs::path(result.path).replace_extension(L".lrc"),data,false,stop)) result.warning+=L" 歌词文件已存在或无法写入";
    }
    return result;
  }
  throw std::runtime_error("没有可用的音源");
}
void DownloadQueue::push(Work work) {
  if (size()>=100) throw std::runtime_error("下载队列已满，请稍后再试");
  waiting_.push_back(std::move(work));
}
void DownloadQueue::cancel() {
  waiting_.clear();
  for (auto& job:running_) job.cancel.request_stop();
}
void DownloadQueue::poll(size_t limit,const Report& done,const std::function<void(const std::string&)>& failed) {
  for (size_t i=0;i<running_.size();) {
    if (running_[i].future.wait_for(std::chrono::seconds(0))!=std::future_status::ready) {++i;continue;}
    Running job=std::move(running_[i]);
    running_.erase(running_.begin()+i);
    try {
      auto result=job.future.get();
      if (!job.cancel.stop_requested() || !result.path.empty()) done(result);
    } catch (const std::exception& e) {
      if (!job.cancel.stop_requested()) failed(e.what());
    }
    i=0;
  }
  while (running_.size()<limit && !waiting_.empty()) {
    // Allocate the slot before starting a future whose destructor may block.
    running_.reserve(limit);
    std::stop_source source;
    auto future=std::async(std::launch::async,waiting_.front(),source.get_token());
    waiting_.pop_front();
    running_.push_back({source,std::move(future)});
  }
}
void DownloadQueue::shutdown() {
  cancel();
  for (auto& job:running_) job.future.wait();
}
}
