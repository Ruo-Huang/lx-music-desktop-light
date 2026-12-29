#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include <unordered_map>
namespace lx::storage {
struct Row { std::unordered_map<std::string,std::string> values; };
class SqliteCompat {
 public:
  SqliteCompat() = default; ~SqliteCompat();
  SqliteCompat(const SqliteCompat&) = delete;
  SqliteCompat& operator=(const SqliteCompat&) = delete;
  bool openReadOnly(const std::filesystem::path& path);
  bool openLibrary(const std::filesystem::path& path);
  using Values = std::vector<std::string>;
  void execute(const char* sql, const Values& params = {},
               const std::function<void(const Values&)>& visit = {});
  void close();
  bool available() const noexcept { return db_ != nullptr; }
  std::vector<Row> query(std::string sql, std::string* error = nullptr);
  std::vector<std::string> tableNames(std::string* error = nullptr);
 private:
  bool open(const std::filesystem::path& path, int flags);
  void* library_{nullptr}; void* db_{nullptr};
  using CloseFn=int(*)(void*); using OpenFn=int(*)(const char*,void**,int,const char*); using ExecFn=int(*)(void*,const char*,int(*)(void*,int,char**,char**),void*,char**); using FreeFn=void(*)(void*);
  CloseFn closeFn_{nullptr}; OpenFn openFn_{nullptr}; ExecFn execFn_{nullptr}; FreeFn freeFn_{nullptr};
  int (*prepare_)(void*,const char*,int,void**,const char**){};
  int (*bind_)(void*,int,const char*,int,void(*)(void*)){};
  int (*step_)(void*){};
  int (*finalize_)(void*){};
  int (*columnCount_)(void*){};
  const unsigned char* (*columnText_)(void*,int){};
  const char* (*message_)(void*){};
};
}

