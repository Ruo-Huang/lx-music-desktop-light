#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <unordered_map>
namespace lx::storage {
struct Row { std::unordered_map<std::string,std::string> values; };
class SqliteCompat {
 public:
  SqliteCompat() = default; ~SqliteCompat();
  bool openReadOnly(const std::filesystem::path& path);
  void close();
  bool available() const noexcept { return db_ != nullptr; }
  std::vector<Row> query(std::string sql, std::string* error = nullptr);
  std::vector<std::string> tableNames(std::string* error = nullptr);
 private:
  void* library_{nullptr}; void* db_{nullptr};
  using CloseFn=int(*)(void*); using OpenFn=int(*)(const char*,void**,int,const char*); using ExecFn=int(*)(void*,const char*,int(*)(void*,int,char**,char**),void*,char**); using FreeFn=void(*)(void*);
  CloseFn closeFn_{nullptr}; OpenFn openFn_{nullptr}; ExecFn execFn_{nullptr}; FreeFn freeFn_{nullptr};
};
}

