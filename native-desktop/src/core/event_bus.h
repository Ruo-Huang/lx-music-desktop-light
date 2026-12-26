#pragma once
#include <functional>
#include <mutex>
#include <typeindex>
#include <unordered_map>
#include <vector>
#include <memory>

namespace lx::core {
class EventBus {
 public:
  template<class Event> void subscribe(std::function<void(const Event&)> callback) {
    std::lock_guard lock(mutex_);
    auto& list = handlers_[std::type_index(typeid(Event))];
    list.push_back([fn = std::move(callback)](const void* event) { fn(*static_cast<const Event*>(event)); });
  }
  template<class Event> void publish(const Event& event) const {
    std::vector<Handler> copy;
    { std::lock_guard lock(mutex_); auto it = handlers_.find(std::type_index(typeid(Event))); if (it != handlers_.end()) copy = it->second; }
    for (const auto& handler : copy) handler(&event);
  }
 private:
  using Handler = std::function<void(const void*)>;
  mutable std::mutex mutex_;
  std::unordered_map<std::type_index, std::vector<Handler>> handlers_;
};
}
