#pragma once
#include <algorithm>
#include <chrono>
#include <functional>
#include <future>
#include <stop_token>
#include <vector>

namespace lx::platform {
// Only the UI thread owns the job list and applies results. Superseded results are discarded.
class UiJobs {
 public:
  enum class Kind { Search, Playback, Import, Cover, Lyrics, Wallpaper, Count };
  using Result=std::function<void()>;
  using Work=std::function<Result(std::stop_token)>;
  using Failed=std::function<void(const std::string&)>;
  ~UiJobs() { shutdown(); }
  bool busy(Kind kind) const {
    for (auto& job:pending_) if (job.kind==kind) return true;
    for (auto& job:jobs_) if (job.kind==kind && !job.stop.stop_requested()) return true;
    return false;
  }
  void cancel(Kind kind) {
    std::erase_if(pending_,[kind](auto& job){return job.kind==kind;});
    for (auto& job:jobs_) if (job.kind==kind) job.stop.request_stop();
  }
  void start(Kind kind,Work work,Failed failed) {
    cancel(kind);
    // Allow one replacement to start while the previous request is unwinding.
    // If both slots are occupied, only keep the latest request of this kind.
    if (std::count_if(jobs_.begin(),jobs_.end(),[kind](auto& job){return job.kind==kind;})>=2) {
      pending_.push_back({kind,std::move(work),std::move(failed)});
      return;
    }
    launch(kind,std::move(work),std::move(failed));
  }
  void poll() {
    for (std::size_t i=0;i<jobs_.size();) {
      if (jobs_[i].task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) {++i;continue;}
      Job job=std::move(jobs_[i]);
      jobs_.erase(jobs_.begin()+i);
      if (job.stop.stop_requested()) {
        auto it=std::find_if(pending_.begin(),pending_.end(),[&](auto& p){return p.kind==job.kind;});
        if (it!=pending_.end()) {
          auto next=std::move(*it);
          pending_.erase(it);
          try { launch(next.kind,std::move(next.work),next.failed); }
          catch (const std::exception& e) { next.failed(e.what()); }
          i=0;
        }
        continue;
      }
      try { job.task.get()(); }
      catch (const std::exception& e) { job.failed(e.what()); }
      // A modal callback may have pumped messages and changed the list.
      i=0;
    }
  }
  void shutdown() {
    pending_.clear();
    for (auto& job:jobs_) job.stop.request_stop();
    jobs_.clear();
  }
 private:
  void launch(Kind kind,Work work,Failed failed) {
    jobs_.reserve(2*static_cast<std::size_t>(Kind::Count)); // Two running jobs per kind, allocated before starting any thread.
    std::stop_source source;
    auto task=std::async(std::launch::async,std::move(work),source.get_token());
    jobs_.push_back({kind,std::move(source),std::move(task),std::move(failed)});
  }
  struct Pending {Kind kind; Work work; Failed failed;};
  std::vector<Pending> pending_;
  struct Job {
    Kind kind;
    std::stop_source stop;
    std::future<Result> task;
    Failed failed;
  };
  std::vector<Job> jobs_;
};
}
