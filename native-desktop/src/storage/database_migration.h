#pragma once
#include "sqlite_compat.h"
#include <filesystem>
#include <string>
#include <vector>
#include <unordered_map>
namespace lx::storage {
struct PlaylistEntry { std::string label; std::string filePath; std::string title; std::string artist; std::string album; };
struct PlaylistSummary { std::string id; std::string name; };
struct MigrationReport { std::filesystem::path database; bool opened{false}; std::vector<std::string> tables; std::vector<std::string> playlists; std::vector<std::string> favorites; std::vector<std::string> settings; std::vector<std::string> downloads; std::unordered_map<std::string,std::size_t> rowCounts; std::string error; };
class DatabaseMigration { public: static MigrationReport inspect(const std::filesystem::path& path); static bool writeJson(const MigrationReport& report,const std::filesystem::path& output); static std::vector<PlaylistEntry> loadPlaylistEntries(const std::filesystem::path& path,std::size_t limit=2000);
  static std::vector<PlaylistEntry> loadPlaylistEntries(const std::filesystem::path& path,const std::string& playlistId,std::size_t limit=2000);
  static std::vector<PlaylistSummary> loadPlaylists(const std::filesystem::path& path);
  static std::vector<std::string> playlistPreview(const std::filesystem::path& path,std::size_t limit=2000); };
}



