#include "database_locator.h"
#include <cstdlib>
namespace lx::storage {
std::vector<std::filesystem::path> DatabaseLocator::findCandidates(){std::vector<std::filesystem::path> roots; if(const char* p=std::getenv("APPDATA"))roots.emplace_back(p); if(const char* p=std::getenv("LOCALAPPDATA"))roots.emplace_back(p); if(const char* p=std::getenv("HOME"))roots.emplace_back(p); std::vector<std::filesystem::path> result; for(const auto& root:roots){if(!std::filesystem::exists(root))continue; std::error_code ec; for(auto it=std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied,ec);it!=std::filesystem::recursive_directory_iterator();it.increment(ec)){if(ec)continue; if(!it->is_regular_file(ec))continue; auto ext=it->path().extension().wstring(); if(ext==L".db"||ext==L".sqlite"||ext==L".sqlite3")result.push_back(it->path());}} return result;}
}
