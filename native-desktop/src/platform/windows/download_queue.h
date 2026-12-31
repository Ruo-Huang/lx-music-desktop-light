#pragma once
#include "preferences.h"
#include "online/service.h"
#include <deque>
#include <future>

namespace lx::platform {
struct DownloadRequest {
  core::Track song;
  Preferences prefs;
  std::wstring list;
  std::vector<std::shared_ptr<online::SourceSession>> sources;
};
struct DownloadResult {
  core::Track song;
  std::filesystem::path path;
  std::wstring warning;
};
DownloadResult saveDownload(const DownloadRequest&,std::stop_token,
                            const online::Fetch&,const online::Transfer&);

// Queue operations run on the UI thread. Workers receive immutable settings and no DB handles.
class DownloadQueue {
 public:
  using Work=std::function<DownloadResult(std::stop_token)>;
  using Report=std::function<void(const DownloadResult&)>;
  ~DownloadQueue() { shutdown(); }
  void push(Work);
  void cancel();
  size_t size() const {return waiting_.size()+running_.size();}
  void poll(size_t limit,const Report& done,const std::function<void(const std::string&)>& failed);
  void shutdown();
 private:
  struct Running {
    std::stop_source cancel;
    std::future<DownloadResult> future;
  };
  std::deque<Work> waiting_;
  std::vector<Running> running_;
};
}
