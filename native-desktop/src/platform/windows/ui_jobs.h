#pragma once
#include <chrono>
#include <functional>
#include <future>
#include <stop_token>
#include <vector>

namespace lx::platform {
// Only the UI thread owns the job list and applies results. Superseded results are discarded.
class UiJobs {
 public:
  enum class Kind { Search, Playback, Download, Import, Cover, Lyrics };
  using Result=std::function<void()>;
  using Work=std::function<Result(std::stop_token)>;
  using Failed=std::function<void(const std::string&)>;
  bool busy(Kind kind) const {
    for (auto& job:jobs_) if (job.kind==kind && !job.stop.stop_requested()) return true;
    return false;
  }
  void cancel(Kind kind) {
    for (auto& job:jobs_) if (job.kind==kind) job.stop.request_stop();
  }
  void start(Kind kind,Work work,Failed failed) {
    if (jobs_.size()>=((kind==Kind::Cover || kind==Kind::Lyrics) ? 6u : 10u)) throw std::runtime_error("请等待上一批任务完成");
    cancel(kind);
    std::stop_source source;
    auto task=std::async(std::launch::async,std::move(work),source.get_token());
    jobs_.push_back({kind,std::move(source),std::move(task),std::move(failed)});
  }
  void poll() {
    for (std::size_t i=0;i<jobs_.size();) {
      if (jobs_[i].task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) {++i;continue;}
      Job job=std::move(jobs_[i]);
      jobs_.erase(jobs_.begin()+i);
      if (job.stop.stop_requested()) continue;
      try { job.task.get()(); }
      catch (const std::exception& e) { job.failed(e.what()); }
      // A modal callback may have pumped messages and changed the list.
      i=0;
    }
  }
  void shutdown() {
    for (auto& job:jobs_) job.stop.request_stop();
    jobs_.clear();
  }
 private:
  struct Job {
    Kind kind;
    std::stop_source stop;
    std::future<Result> task;
    Failed failed;
  };
  std::vector<Job> jobs_;
};
}
