#pragma once
#include "core/playlist.h"
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <vector>

namespace lx::online {
struct Request {
  std::string url, method="GET", headers, body;
  int timeout=5000;
};
struct Response { int status; std::string body, headers; };
using Fetch = std::function<Response(const Request&)>;
using Sink = std::function<void(const char*,std::size_t)>;
using Transfer = std::function<void(const std::string&, const Sink&)>;
struct Script { std::string name, code; };
struct Resolved { std::string url, quality; bool cached=false; };
struct CatalogPage {
  std::vector<core::Track> tracks;
  std::vector<std::string> unavailable;
};

std::vector<core::Track> search(const std::string& source,const std::string& query,
                               unsigned page,const Fetch& fetch,std::stop_token stop={});
CatalogPage searchPage(const std::string& source,const std::string& query,
                       unsigned page,const Fetch& fetch,std::stop_token stop={});
std::string inspect(const Script& script);
// One session per selected source. Playback and downloads share its initialized JS state.
class SourceSession {
 public:
  explicit SourceSession(Script script);
  ~SourceSession();
  void clearCache();
  std::string lyrics(const std::string& metadata,const Fetch&,std::stop_token);
  Resolved resolvePlayback(const std::string& metadata,const std::string& quality,
                           const Fetch& fetch,std::stop_token stop,
                           const std::function<void(int)>& countdown);
  Resolved resolve(const std::string& metadata,const std::string& quality,
                   const Fetch& fetch,std::stop_token stop={});
 private:
  std::string invoke(const std::string&,const std::string&,const Fetch&,std::stop_token,bool);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
Resolved resolve(const Script& script,const std::string& metadata,const std::string& quality,
                 const Fetch& fetch,std::stop_token stop={});

void validateUrl(const std::string& url);
void validateStream(const std::string& url);
Response request(const Request& req,std::stop_token stop={});
void transfer(const std::string& url,const Sink& sink,std::stop_token stop={});
std::wstring safeComponent(std::wstring value);
using BeforePublish=std::function<void(const std::filesystem::path&)>;
std::filesystem::path download(const std::string& url, const std::filesystem::path& directory,
                              std::wstring name,const Transfer& read,std::stop_token stop={},
                              bool skipExists=false,const BeforePublish& prepare={});
}
