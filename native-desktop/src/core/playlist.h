#pragma once
#include <array>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace lx::core {
struct Track {
  std::string id, title, artist, album, duration, filePath, songId;
  std::string source = "local";
  std::string onlineJson{};
};

enum class SortField { Title, Album, Artist, Duration, Source };
enum class SortDirection { Ascending, Descending, Random };
using Indices = std::vector<std::size_t>;
bool durationMismatch(std::string_view catalog,unsigned streamSeconds);
Indices sortedOrder(const std::vector<Track>& tracks, SortField field, SortDirection direction);
std::vector<Indices> duplicateGroups(const std::vector<Track>& tracks);

enum class PlayMode { ListLoop, Random, Sequential, SingleLoop, None };
inline constexpr std::array modeKeys{"listLoop", "random", "list", "singleLoop", "none"};
enum class Advance { Previous, Next, Finished };
class PlaybackOrder {
 public:
  // The caller resets the history after editing the playing list or picking a new song.
  void reset();
  void pick(std::size_t index,std::size_t size);
  std::optional<std::size_t> next(PlayMode mode, std::size_t size,
      std::optional<std::size_t> current, Advance event);
 private:
  Indices cycle_;
  std::size_t cursor_ = 0;
};
}
