#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
namespace lx::storage {
class Settings {
 public:
  explicit Settings(std::filesystem::path path);
  bool load(); bool save() const;
  std::string get(std::string_view key, std::string fallback = {}) const;
  void set(std::string key, std::string value);
  const std::filesystem::path& path() const noexcept { return path_; }
 private:
  std::filesystem::path path_; std::unordered_map<std::string,std::string> values_;
};
}
