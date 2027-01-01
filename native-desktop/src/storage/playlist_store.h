#pragma once
#include "sqlite_compat.h"
#include "core/playlist.h"
#include <utility>

namespace lx::storage {
struct Playlist {
  std::string id, name;
};
using core::Track;

std::string utf8Path(const std::filesystem::path& path);
bool isAudioFile(const std::filesystem::path& path);
#ifdef _WIN32
Track readFileTags(const std::filesystem::path& path);
#endif

// Only the application's own library is writable. Imported databases are read-only.
class PlaylistStore {
 public:
  explicit PlaylistStore(const std::filesystem::path& library, bool seed = true);
  std::vector<Playlist> lists();
  std::vector<Track> tracks(const std::string& list);
  void recordDownload(const Track& song,const std::filesystem::path& file);
  std::vector<Track> downloads();
  std::vector<Track> lastOnline();
  void forgetDownload(const std::string& id);
  std::string active();
  void select(const std::string& id);
  std::string create(const std::string& name);
  void rename(const std::string& id, const std::string& name);
  void erase(const std::string& id);
  std::size_t addFiles(const std::string& list, const std::vector<std::filesystem::path>& paths);
  void fillLocalTags(const std::string& list);
  void removeTrack(const std::string& list, const std::string& track);
  void removeTracks(const std::string& list, const std::vector<std::string>& ids);
  void sort(const std::string& list, core::SortField field, core::SortDirection direction);
  core::PlayMode playMode();
  void setPlayMode(core::PlayMode mode);
  bool copyTrack(const std::string& track, const std::string& destination);
  bool saveOnline(const std::string& list,const std::string& metadata);
  std::string onlineMetadata(const std::string& track);
  std::string option(const std::string& key);
  void setOption(const std::string& key,const std::string& value);
  std::vector<std::string> sourceNames();
  void setSourceOrder(const std::vector<std::string>& names,bool enable=false);
  void removeSource(const std::string& name);
  void moveTrack(const std::string& list, const std::string& track, int direction);
  std::string importFile(const std::filesystem::path& source);
  void exportFile(const std::filesystem::path& path, const std::string& list);

 private:
  SqliteCompat db_;
  std::string insert(const std::string& name, bool allowSuffix);
  std::string importJson(const std::string& json);
  std::string importDatabase(const std::filesystem::path& source);
};
}
