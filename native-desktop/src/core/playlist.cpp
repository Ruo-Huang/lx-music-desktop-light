#include "playlist.h"
#include <algorithm>
#include <charconv>
#include <numeric>
#include <string_view>
#include <unordered_map>
#ifdef _WIN32
#include <windows.h>
#endif

namespace lx::core {
namespace {
std::mt19937& generator() {
  static thread_local std::mt19937 rng(std::random_device{}());
  return rng;
}
int seconds(std::string_view text) {
  int total = 0;
  for (int i=0; i<3; ++i) {
    auto sep=text.find(':');
    auto part=text.substr(0,sep);
    int value=0;
    auto [end,error]=std::from_chars(part.data(),part.data()+part.size(),value);
    if (error!=std::errc{} || end!=part.data()+part.size() || value<0 ||
        (i>0 && value>=60) || total>35000000) return -1;
    if (sep==std::string_view::npos) return total*60+value;
    total=total*60+value;
    text.remove_prefix(sep+1);
  }
  return -1;
}
#ifdef _WIN32
std::wstring wide(const std::string& text) {
  int n=MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0);
  std::wstring result(n,0);
  MultiByteToWideChar(CP_UTF8,0,text.data(),static_cast<int>(text.size()),result.data(),n);
  return result;
}
std::string sortKey(const std::string& text) {
  if (text.empty()) return {};
  const auto value=wide(text);
  constexpr DWORD flags=LCMAP_SORTKEY | NORM_IGNORECASE | SORT_DIGITSASNUMBERS;
  int size=LCMapStringEx(LOCALE_NAME_USER_DEFAULT,flags,value.c_str(),-1,nullptr,0,nullptr,nullptr,0);
  if (!size) return text;
  std::string key(size,'\0');
  LCMapStringEx(LOCALE_NAME_USER_DEFAULT,flags,value.c_str(),-1,
                reinterpret_cast<wchar_t*>(key.data()),size,nullptr,nullptr,0);
  return key;
}
#else
std::string sortKey(const std::string& text) { return text; }
#endif
std::string duplicateKey(std::string name) {
  auto start=name.find_first_not_of(" \t\r\n");
  if (start==std::string::npos) return {};
  name=name.substr(start,name.find_last_not_of(" \t\r\n")-start+1);
  for (auto& c:name) if (c>='A' && c<='Z') c+=('a'-'A');
  return name;
}
}

bool durationMismatch(std::string_view catalog,unsigned streamSeconds) {
  const int expected=seconds(catalog);
  if (expected<=0 || streamSeconds==0) return false;
  const auto actual=static_cast<long long>(streamSeconds);
  const auto difference=std::max(actual-expected,expected-actual);
  // Allow rounding, encoder padding and small differences between editions.
  return difference>5 && difference*5>expected;
}

Indices sortedOrder(const std::vector<Track>& tracks, SortField field, SortDirection direction) {
  Indices order(tracks.size());
  std::iota(order.begin(),order.end(),0);
  if (direction==SortDirection::Random) {
    std::shuffle(order.begin(),order.end(),generator());
    if (order.size()>1 && std::is_sorted(order.begin(),order.end()))
      std::swap(order.front(),order.back());
    return order;
  }
  auto stableSort=[&](const auto& keys) {
    std::stable_sort(order.begin(),order.end(),[&](auto a,auto b){
      return direction==SortDirection::Ascending ? keys[a]<keys[b] : keys[b]<keys[a];
    });
  };
  if (field==SortField::Duration) {
    std::vector<int> values;
    for (const auto& t:tracks) values.push_back(seconds(t.duration));
    stableSort(values);
  } else {
    std::vector<std::string> keys;
    for (const auto& t:tracks) {
      auto& value=field==SortField::Album ? t.album : field==SortField::Artist ? t.artist :
                  field==SortField::Source ? t.source : t.title;
      keys.push_back(sortKey(value));
    }
    stableSort(keys);
  }
  return order;
}

std::vector<Indices> duplicateGroups(const std::vector<Track>& tracks) {
  std::unordered_map<std::string,std::size_t> index;
  std::vector<Indices> result;
  for (std::size_t i=0;i<tracks.size();++i) {
    auto name=duplicateKey(tracks[i].title);
    if (name.empty()) continue;
    auto [entry,inserted]=index.try_emplace(name,result.size());
    if (inserted) result.emplace_back();
    result[entry->second].push_back(i);
  }
  std::erase_if(result,[](const auto& group){return group.size()<2;});
  return result;
}

void PlaybackOrder::pick(std::size_t index,std::size_t size) {
  if (cycle_.size()!=size || index>=size) {reset();return;}
  auto it=std::find(cycle_.begin(),cycle_.end(),index);
  if (it==cycle_.end()) {reset();return;}
  if (cursor_+1<size && size_t(it-cycle_.begin())>cursor_) ++cursor_;
  std::iter_swap(cycle_.begin()+cursor_,it);
}
void PlaybackOrder::reset() { cycle_.clear(); cursor_=0; }
std::optional<std::size_t> PlaybackOrder::next(PlayMode mode,std::size_t size,
    std::optional<std::size_t> current,Advance event) {
  if (!size || (current && *current>=size)) return {};
  if (event==Advance::Finished) {
    if (!current || mode==PlayMode::None) return {};
    if (mode==PlayMode::SingleLoop) return current;
    if (mode==PlayMode::Sequential && *current+1==size) return {};
  }
  const bool back=event==Advance::Previous;
  if (mode!=PlayMode::Random) {
    reset();
    if (!current) return back ? size-1 : 0;
    return (*current+(back ? size-1 : 1))%size;
  }
  if (size==1) return 0;
  if (!current || cycle_.size()!=size || cycle_[cursor_]!=*current) {
    cycle_.resize(size);
    std::iota(cycle_.begin(),cycle_.end(),0);
    std::shuffle(cycle_.begin(),cycle_.end(),generator());
    cursor_=0;
    if (!current) return cycle_.front();
    std::iter_swap(cycle_.begin(),std::find(cycle_.begin(),cycle_.end(),*current));
  }
  if (back) {
    cursor_=(cursor_+size-1)%size;
  } else if (++cursor_==size) {
    cursor_=0;
    std::shuffle(cycle_.begin(),cycle_.end(),generator());
    if (cycle_.front()==*current) std::swap(cycle_.front(),cycle_.back());
  }
  return cycle_[cursor_];
}
}
