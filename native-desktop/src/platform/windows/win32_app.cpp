#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <atomic>
#include <objidl.h>
#include "now_playing.h"
#include <gdiplus.h>
#include "icons.h"
#include "light_icon.h"
#include <cstdlib>
#include <chrono>
#include "../../audio/wav_player.h"
#include <memory>
#include <optional>
#include <windowsx.h>
#include <shlobj.h>
#include "storage/playlist_store.h"
#include "windows_shell.h"
#include "settings_view.h"
#include "detail_view.h"
#include "playback_log.h"
#include "download_queue.h"
#include "audio/wasapi_output.h"
#include <commdlg.h>
#include <set>
#include <map>
#include <cmath>
#include "window_layout.h"
#include "playlist_dialogs.h"
#include "ui_jobs.h"
#include "audio/stream_player.h"
#include "online/service.h"

namespace {
using namespace lx::platform;
using lx::storage::Track;
using lx::core::Advance;
using lx::core::PlayMode;
namespace fs = std::filesystem;
WindowsShell g_shell;
Preferences prefs;
SettingsView settings;
DetailView detail;
PlaybackLog playbackLog;
bool details=false,fullscreen=false,keepAwake=false;
WINDOWPLACEMENT oldPlacement{sizeof(WINDOWPLACEMENT)};
int detailLine=-1,dragLine=-1,dragStart{},dragOrigin{};
size_t sungChars{};
double elapsedSeconds{},pendingSeek{};
ULONGLONG retrySaveAt{},lastSaved{},deviceCheck{},skipAt{};
std::wstring deviceId;
std::set<std::string> failedIds;
void changeSetting(P,int);
void showDetails(bool);
void runAction(Action);
void applyKeys(bool);
void restorePlayback();
void remember();
void toggleFull();
void changeFonts();
void step(Advance);
void seekTo(double);
void requestExit();

Lyrics g_lyrics;
std::wstring toWide(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L' ');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
constexpr COLORREF background=RGB(255,255,255), sidebar=RGB(247,251,249), footer=background;
constexpr COLORREF railColor=RGB(230,247,240),panel=RGB(238,247,243),highlight=RGB(218,244,232);
constexpr COLORREF accent=RGB(32,161,112),ink=RGB(25,135,94),primary=RGB(44,57,54);
constexpr COLORREF muted=RGB(105,125,117),lineColor=RGB(227,237,231);
constexpr int baseId = 300;
HWND mainWindow{}, controls[ControlCount]{};
HFONT normalFont{}, titleFont{}, smallFont{}, boldFont{}, compactFont{};
HBRUSH darkBrush{}, sideBrush{}, footerBrush{}, panelBrush{};
int dpi = 96;
Layout layout(1100,700);
Page page=Page::Library;
Browse browse=Browse::Tracks;
std::vector<Track> downloaded;
std::wstring queries[4],detailId,detailName,clockLabel=L"00:00 / 00:00";
unsigned listPage=1;
Control hovered=ControlCount,fly=ControlCount;
HWND tips{};
std::array<std::wstring,ControlCount> tipText;
int hoverRow=-1;
bool netCover=true,netLyrics=true;
CoverImage cover;
void hideFlyout();
void openFlyout(Control id);
void toggleDesktop() {
  changeSetting(P::Desktop,!prefs[P::Desktop]);
  InvalidateRect(controls[LyricButton],nullptr,TRUE);
}

std::unique_ptr<lx::storage::PlaylistStore> library;
std::vector<lx::storage::Playlist> lists;
std::vector<Track> songs;
std::vector<std::size_t> visible;
std::string activeList, playingList;
std::wstring listTitle;
std::optional<Track> current;
struct PlaybackFailure {
  Track track;
  std::string list;
  std::wstring details;
};
std::optional<PlaybackFailure> lastFailure;
lx::audio::WavPlayer player;
lx::audio::StreamPlayer stream;
UiJobs jobs;
DownloadQueue downloads;
std::wstring downloadStatus;
void pollDownloads();
using Task=UiJobs::Kind;
namespace online=lx::online;
bool onlineView=false;
std::vector<Track> results,searchQueue;
std::wstring searchMessage;
unsigned searchPage=1;
Control platform=Combined;
constexpr std::array platformIds{"all","wy","tx","kg","kw","mg"};
constexpr std::array platformNames{L"综合",L"网易云",L"QQ",L"酷狗",L"酷我",L"咪咕"};
std::wstring platformName(const std::string& id) {
  auto it=std::find(platformIds.begin(),platformIds.end(),id);
  if (it!=platformIds.end()) return platformNames[it-platformIds.begin()];
  return id=="local" ? L"本地" : id.empty() ? L"未知" : toWide(id);
}

constexpr std::array qualityNames{L"自动",L"128 kbps",L"320 kbps",L"FLAC",L"24 bit FLAC"};
bool browsingLists(){ return onlineView && browse==Browse::Playlists; }
const std::vector<Track>& displayed() {
  static const std::vector<Track> empty;
  if (page==Page::Downloads) return downloaded;
  if (page==Page::Settings) return empty;
  return onlineView ? results : songs;
}
void resize();
void sourceMenu();
void runSearch(unsigned page);
void downloadTrack(Track track);
PlayMode playMode=PlayMode::ListLoop;
lx::core::PlaybackOrder playback;
constexpr std::array modeNames{L"列表循环",L"列表随机",L"顺序播放",L"单曲循环",L"禁用歌曲切换"};

int px(int value) { return MulDiv(value,dpi,96); }
int dp(int value) { return MulDiv(value,96,dpi); }
RECT bounds(Box b) { return {px(b.x),px(b.y),px(b.right()),px(b.bottom())}; }
std::wstring textOf(HWND control) {
  std::wstring value(GetWindowTextLengthW(control)+1, L'\0');
  value.resize(GetWindowTextW(control,value.data(),static_cast<int>(value.size())));
  return value;
}
std::string utf8(const std::wstring& text) {
  int n = WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
  std::string result(n,'\0');
  WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),result.data(),n,nullptr,nullptr);
  return result;
}
std::wstring titleOf(const Track& t) {
  if (!t.title.empty()) return toWide(t.title);
  return t.filePath.empty() ? L"未命名歌曲" : fs::path(toWide(t.filePath)).stem().wstring();
}
void status(const std::wstring& value) { SetWindowTextW(controls[Status],value.c_str()); }
int selection(Control id) { return static_cast<int>(SendMessageW(controls[id],LB_GETCURSEL,0,0)); }
bool valid(int index, std::size_t count) { return index>=0 && static_cast<std::size_t>(index)<count; }
const Track* selectedTrack() {
  int i = selection(Songs);
  return valid(i,visible.size()) && visible[i]<displayed().size() ? &displayed()[visible[i]] : nullptr;
}
void toggle(Control id, bool enabled) {
  if (bool(IsWindowEnabled(controls[id])) != enabled) {
    EnableWindow(controls[id],enabled);
    InvalidateRect(controls[id],nullptr,TRUE);
  }
}
void updateActions() {
  auto t = selectedTrack();
  bool unfiltered = GetWindowTextLengthW(controls[Search])==0;
  toggle(Up,t && unfiltered && selection(Songs)>0);
  toggle(Down,t && unfiltered && selection(Songs)+1<static_cast<int>(visible.size()));
  toggle(Remove,t!=nullptr);
  toggle(Collect,t!=nullptr);
  toggle(OpenDir,t!=nullptr);
  toggle(Download,page==Page::Downloads ? downloads.size()!=0 : prefs[P::Downloads] && onlineView && t);
  if (page==Page::Downloads || onlineView) {
    const wchar_t* title=onlineView ? L"加入下载队列" : downloads.size() ? L"取消全部下载" : L"当前没有下载任务";
    if (textOf(controls[Download])!=title) SetWindowTextW(controls[Download],title);
  }
  toggle(PrevPage,searchPage>1 && !jobs.busy(Task::Search));
  toggle(NextPage,!results.empty() && !jobs.busy(Task::Search) && searchPage<999);
}
void setItems(Control control, int count, int chosen) {
  auto h = controls[control];
  SendMessageW(h,LB_SETCOUNT,count,0);
  SendMessageW(h,LB_SETCURSEL,chosen,0);
  if (chosen<0) SendMessageW(h,LB_SETTOPINDEX,0,0);
  InvalidateRect(h,nullptr,TRUE);
}
void filter(const std::string& keep = {}) {
  std::wstring q = onlineView ? L"" : textOf(controls[Search]);
  hoverRow=-1;
  visible.clear();
  int selected = -1;
  for (std::size_t i=0; i<displayed().size(); ++i) {
    const auto& song = displayed()[i];
    if (!q.empty()) {
      auto haystack = titleOf(song) + L" " + toWide(song.artist) + L" " + toWide(song.album);
      if (FindStringOrdinal(FIND_FROMSTART,haystack.c_str(),-1,q.c_str(),-1,TRUE)<0) continue;
    }
    if (song.id==keep) selected=static_cast<int>(visible.size());
    visible.push_back(i);
  }
  setItems(Songs,static_cast<int>(visible.size()),selected);
  updateActions();
  InvalidateRect(mainWindow,nullptr,FALSE);
}
void reloadTracks(const std::string& keep = {}) {
  songs = library->tracks(activeList);
  if (playingList==activeList) playback.reset();
  filter(keep);
}
void reloadLists() {
  auto next = library->active();
  lists = library->lists();
  auto it = std::find_if(lists.begin(),lists.end(),[&](const auto& list){return list.id==next;});
  if (it==lists.end()) throw std::runtime_error("没有可读取的歌单");
  listTitle = toWide(it->name);
  setItems(Lists,static_cast<int>(lists.size()),static_cast<int>(it-lists.begin()));
  if (activeList!=next) {
    activeList = next;
    SetWindowTextW(controls[Search],L"");
    reloadTracks();
  }
  InvalidateRect(mainWindow,nullptr,FALSE);
}

void updateClock(const std::wstring& label) {
  if (clockLabel==label) return;
  clockLabel=label;
  auto rect=bounds(layout.clock);
  InvalidateRect(mainWindow,&rect,FALSE);
}
void showCover(CoverImage image) {
  cover=std::move(image);
  auto rect=bounds(layout.art);
  InvalidateRect(mainWindow,details?nullptr:&rect,FALSE);
}
void clearMedia() {
  jobs.cancel(Task::Cover);
  jobs.cancel(Task::Lyrics);
  showCover({});
  g_lyrics.clear();
  detail.resetSong();
  if (dragLine>=0 && GetCapture()==mainWindow) ReleaseCapture();
  detailLine=dragLine=-1;
  elapsedSeconds=0;
  sungChars=0;
  if (details) InvalidateRect(mainWindow,nullptr,FALSE);
  g_shell.setTaskbarProgress(0,0,false);
  g_shell.setLyrics(L"暂无歌词");
  updateClock(L"00:00 / 00:00");
}
// Do not restart unrelated queries when one of the two network settings changes.
void refreshCover() {
  jobs.cancel(Task::Cover);
  if (!current) return;
  try {
    auto song=*current;
    if (netCover && song.filePath.empty() && song.onlineJson.empty()) song.onlineJson=library->onlineMetadata(song.id);
    jobs.start(Task::Cover,[song=std::move(song),enabled=netCover](std::stop_token stop){
      auto image=loadCover(song,enabled,stop);
      return [image]{showCover(image);};
    },[](const auto&){showCover({});});
  } catch (const std::exception&) {showCover({});}
}
std::shared_ptr<online::SourceSession> activeSource;
struct SourcePlan {
  std::vector<std::string> order;
  size_t next{};
  std::string data,quality;
  std::wstring errors;
  // Hold at most one previous session until this source selection completes.
  // The weak session map can then reuse the winning fallback on replay.
  std::shared_ptr<online::SourceSession> previous;
  bool remaining() const {return next<order.size();}
};
SourcePlan sourcePlan;
std::map<std::string,std::weak_ptr<online::SourceSession>> fallbackSources;
void refreshLyrics(bool force=false) {
  jobs.cancel(Task::Lyrics);
  if (!current) return;
  try {
    auto song=*current;
    if (netLyrics && song.filePath.empty() && song.onlineJson.empty()) song.onlineJson=library->onlineMetadata(song.id);
    jobs.start(Task::Lyrics,[song=std::move(song),enabled=netLyrics,force,session=activeSource,
                             words=prefs[P::Karaoke],traditional=prefs[P::Traditional]](std::stop_token stop){
      auto raw=lyricsFor(song,enabled,force,stop,session.get());
      if (traditional) raw.traditional();
      auto data=raw.lines(words);
      return [data=std::move(data)]() mutable {
        if (dragLine>=0 && GetCapture()==mainWindow) ReleaseCapture();
        detailLine=dragLine=-1;
        sungChars=0;
        detail.resetSong();
        g_lyrics=std::move(data);
        if (details) InvalidateRect(mainWindow,nullptr,FALSE);
      };
    },[](const auto&){});
  } catch (const std::exception&) {
    // Background metadata capacity can be exhausted during rapid track changes.
    // Keep the active audio stream and the local playback queue intact.
  }
}
void refreshMedia() {
  refreshLyrics();
  refreshCover();
}
void samplePlayback() {
  if (!current) return;
  playbackLog.sample(current->title,stream.active() ? stream.playedMs() : player.playedMs());
}
void finishPlaybackLog() {
  samplePlayback();
  playbackLog.finish();
}
void configurePlaybackLog() {
  playbackLog.configure(prefs.logDirectory(),prefs[P::LogHistory],prefs[P::LogDuration]);
  settings.logError=false;
}
void resetPlayer() {
  finishPlaybackLog();
  sourcePlan={};
  activeSource.reset();
  skipAt=0;
  pendingSeek=0;
  failedIds.clear();
  if (details) showDetails(false);
  jobs.cancel(Task::Playback);
  stream.stop();
  player.stop();
  playback.reset();
  current.reset();
  playingList.clear();
  clearMedia();
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  SetWindowTextW(controls[Play],L"播放");
  status(L"双击歌曲开始播放");
  InvalidateRect(controls[Songs],nullptr,FALSE);
}
std::string quality() {
  return qualities[prefs[P::Quality]];
}

std::shared_ptr<std::atomic_int> sourceCountdown;
bool warnedDuration=false;
std::vector<std::string> sourceOrder(bool fallback) {
  auto primary=library->option("online.name");
  if (primary.empty()) throw std::runtime_error("请先在「设置 → 音源设置」导入或启用可信的 LX 音源脚本");
  auto names=library->sourceNames();
  if (names.empty() || names.front()!=primary) throw std::runtime_error("请重新选择首选音源");
  if (!fallback) names.resize(1);
  return names;
}
std::shared_ptr<online::SourceSession> sourceSession(const std::string& name) {
  if (auto cached=fallbackSources[name].lock()) return cached;
  auto code=library->option("online.script."+name);
  if (code.empty()) throw std::runtime_error("音源脚本为空");
  auto session=std::make_shared<online::SourceSession>(online::Script{name,std::move(code)});
  fallbackSources[name]=session;
  return session;
}
std::string metadata(const Track& t) {
  auto data=t.onlineJson.empty() ? library->onlineMetadata(t.id) : t.onlineJson;
  if (data.empty() || data=="{}") throw std::runtime_error("歌曲来源信息不完整，请重新搜索");
  return data;
}
float volume() {return SendMessageW(controls[Volume],TBM_GETPOS,0,0)/100.0f;}
void playbackFailed(const std::wstring& reason) {
  if (activeSource) activeSource->clearCache();
  activeSource.reset();
  sourcePlan.previous.reset();
  if (current) {
    auto name=sourcePlan.next ? toWide(sourcePlan.order[sourcePlan.next-1]) : toWide(library->option("online.name"));
    lastFailure=PlaybackFailure{*current,playingList,
        titleOf(*current)+L"  ·  "+platformName(current->source)+L"\n音源文件  "+name+
        L"\n\n"+reason+L"\n\n可从「音源设置」选择已导入的其他可信音源重试。"};
  }
  jobs.cancel(Task::Playback);
  if (prefs[P::SkipErrors] && current && !playingList.empty() && playMode!=PlayMode::None &&
      failedIds.insert(current->id).second && failedIds.size()<32) {
    finishPlaybackLog();
    player.stop();
    stream.stop();
    skipAt=GetTickCount64()+1200;
    status(L"播放失败，即将切歌  ·  "+reason);
    SetWindowTextW(controls[Play],L"取消");
    return;
  }
  resetPlayer();
  status(L"播放失败（点击查看）  "+reason);
}
// Snapshot the two network operations for each worker. Only the window test
// substitutes a local transport. URLs supplied by scripts always pass validation.
struct PlaybackTransport {
  online::Response (*fetch)(const std::string&,const online::Request&,std::stop_token)
    =[](const std::string&,const online::Request& req,std::stop_token stop){return online::request(req,stop);};
  void (*validate)(const online::Resolved&)
    =[](const online::Resolved& result){online::validateStream(result.url);};
};
PlaybackTransport playbackTransport;
void trySource(std::wstring failure={}) {
  if (!current) return;
  if (sourcePlan.order.empty()) { playbackFailed(failure); return; }
  if (stream.active()) {
    // A replacement stream belongs to the same play. Keep the accumulated
    // duration and history entry, but start a fresh media clock.
    samplePlayback();
    playbackLog.restartClock();
    auto pos=stream.positionMs();
    if (pos) pendingSeek=pos/1000.;
    stream.stop();
    clearMedia();
  }
  if (!failure.empty() && activeSource) activeSource->clearCache();
  for (;;) {
    if (!failure.empty() && sourcePlan.next) {
      auto name=toWide(sourcePlan.order[sourcePlan.next-1]);
      sourcePlan.errors+=name+L"  ·  "+failure.substr(0,240)+L"\n";
    }
    if (!sourcePlan.remaining() || (sourcePlan.next && !prefs[P::PlayFallback])) {
      playbackFailed(sourcePlan.errors);
      return;
    }
    auto name=sourcePlan.order[sourcePlan.next++];
    try {
      // Load only the attempted script. Failed sessions can be released
      // immediately unless a download is still using them.
      activeSource=sourceSession(name);
      auto label=toWide(name)+L"   "+std::to_wstring(sourcePlan.next)+L"/"+std::to_wstring(sourcePlan.order.size());
      status(L"正在解析音源   "+label);
      SetWindowTextW(controls[Play],L"取消");
      sourceCountdown=std::make_shared<std::atomic_int>(-1);
      jobs.start(Task::Playback,[script=activeSource,data=sourcePlan.data,q=sourcePlan.quality,
                                 last=!sourcePlan.remaining(),remaining=sourceCountdown,label,name,io=playbackTransport](std::stop_token stop) {
        auto fetch=[stop,name,io](const auto& req){return io.fetch(name,req,stop);};
        auto resolved=last ? script->resolvePlayback(data,q,fetch,stop,[remaining](int seconds){remaining->store(seconds);})
                           : script->resolve(data,q,fetch,stop);
        io.validate(resolved);
        return [url=std::move(resolved.url),label]{
          if (!stream.start(toWide(url),volume())) throw std::runtime_error("无法打开音频流");
          status(L"连接音频流   "+label);
          refreshMedia();
        };
      },[](const auto& error){trySource(toWide(error));});
      return;
    } catch (const std::exception& e) {failure=toWide(e.what());}
  }
}
void startOnline(const Track& t) {
  warnedDuration=false;
  sourcePlan.order=sourceOrder(prefs[P::PlayFallback]);
  sourcePlan.data=metadata(t);
  sourcePlan.quality=quality();
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  InvalidateRect(controls[Songs],nullptr,FALSE);
  trySource();
}
void playTrack(Track song, std::string list,double start=0,bool resume=false) {
  if (resume) playbackLog.restartClock();
  else finishPlaybackLog();
  sourcePlan={};
  if (song.filePath.empty() && song.source!="local" && stream.active() && !stream.failed() && !stream.opening())
    sourcePlan.previous=std::move(activeSource);
  activeSource.reset();
  player.stop();
  stream.stop();
  skipAt=0;
  pendingSeek=start;
  clearMedia();
  jobs.cancel(Task::Playback);
  if (failedIds.contains(song.id)) {resetPlayer();status(L"没有更多可播放的歌曲");return;}
  current=song;
  playingList=list;
  deviceId=prefs[P::PauseDevice] ? lx::audio::defaultDeviceId() : L"";
  lastSaved=retrySaveAt=0;
  lastFailure.reset();
  if (song.filePath.empty() && song.source!="local") {
    try { startOnline(song); }
    catch (const std::exception& e) {playbackFailed(toWide(e.what()));}
    return;
  }
  const fs::path path(toWide(song.filePath));
  std::error_code ec;
  if (path.empty() || !fs::is_regular_file(path,ec)) {
    playbackFailed(path.empty() ? L"该歌曲没有本地文件路径" : L"找不到文件   " + titleOf(song));
    return;
  }
  std::string error;
  player.setVolume(volume());
  pendingSeek=0;
  if (!player.start(path,&error,{},prefs[P::Channels],start)) {
    playbackFailed(toWide(error));
    return;
  }
  current = song;
  playingList = list;
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  SetWindowTextW(controls[Play],L"暂停");
  InvalidateRect(controls[Songs],nullptr,FALSE);
  status(L"正在读取歌词…");
  refreshMedia();
}
void playDisplayed(const Track& song) {
  failedIds.clear();
  if (prefs[P::ClearPlayed] || playingList!=activeList || page!=Page::Library) playback.reset();
  else {
    auto it=std::find_if(songs.begin(),songs.end(),[&](const Track& t){return t.id==song.id;});
    playback.pick(it-songs.begin(),songs.size());
  }
  if (browsingLists() || page==Page::Settings) return;
  if (page!=Page::Library) searchQueue=displayed();
  else searchQueue.clear();
  playTrack(song,page!=Page::Library ? "@search" : activeList);
}
void step(Advance event) {
  if (event!=Advance::Finished) failedIds.clear();
  // Keep playback attached to the originating list, even while browsing another list.
  std::vector<Track> other;
  auto id=playingList;
  if (id.empty()) {
    if (browsingLists() || page==Page::Settings || displayed().empty()) return;
    id=page!=Page::Library ? "@search" : activeList;
    if (page!=Page::Library) searchQueue=displayed();
  }
  if (id!=activeList && id!="@search") other=library->tracks(id);
  const auto& queue=id=="@search" ? searchQueue : id==activeList ? songs : other;
  auto it = std::find_if(queue.begin(),queue.end(),[](const auto& t){ return current && current->id==t.id; });
  std::optional<std::size_t> index;
  if (it!=queue.end()) index=static_cast<std::size_t>(it-queue.begin());
  auto mode=!failedIds.empty() && playMode==PlayMode::SingleLoop ? PlayMode::ListLoop : playMode;
  auto next=playback.next(mode,queue.size(),index,event);
  if (event==Advance::Finished) {
    for (size_t i=0;next && i<queue.size();++i) {
      const auto& item=queue[*next];
      if (library->option("dislike."+item.source+"."+(item.filePath.empty()?item.songId:item.filePath))!="1") break;
      if (i+1==queue.size()) {next.reset();break;}
      next=playback.next(mode==PlayMode::SingleLoop?PlayMode::ListLoop:mode,queue.size(),next,event);
    }
  }
  if (next) playTrack(queue[*next],id);
  else {
    resetPlayer();
    status(L"播放已结束");
  }
}
void playOrPause() {
  if (skipAt || jobs.busy(Task::Playback) || stream.opening()) { resetPlayer(); return; }
  if (current && !stream.active() && !player.sampleRate()) {playTrack(*current,playingList,pendingSeek,true);return;}
  if (stream.active()) {
    auto pause=!stream.paused();
    stream.setPaused(pause);
    SetWindowTextW(controls[Play],pause ? L"播放" : L"暂停");
  } else if (current) {
    player.setPaused(!player.paused());
    SetWindowTextW(controls[Play],player.paused() ? L"播放" : L"暂停");
  } else if (auto t = selectedTrack()) playDisplayed(*t);
  else if (!visible.empty()) {
    if (playMode==PlayMode::Random && visible.size()==displayed().size()) step(Advance::Next);
    else playDisplayed(displayed()[visible.front()]);
  }
}
std::wstring timeText(unsigned seconds) {
  return (seconds<600?L"0":L"")+std::to_wstring(seconds/60)+L":"+(seconds%60<10 ? L"0" : L"")+std::to_wstring(seconds%60);
}
void remember() {
  if ((!prefs[P::AutoPlay] && !prefs[P::Resume]) || (!stream.active() && !player.sampleRate()) || !current || skipAt || jobs.busy(Task::Playback) || stream.opening() || playingList.empty()) return;
  auto list=playingList;
  if (list=="@search") {
    if (current->id.starts_with("dl:")) list="@downloads";
    else if (!current->onlineJson.empty() && (prefs[P::AutoPlay] || prefs[P::Resume])) {
      if (!lastSaved || current->onlineJson!=library->option("player.lastOnline"))
        library->setOption("player.lastOnline",current->onlineJson);
    } else return;
  }
  auto seconds=stream.active()?stream.positionMs()/1000:player.sampleRate()?player.positionFrames()/player.sampleRate():0;
  library->setOption("player.last",list+"|"+current->id+"|"+std::to_string(prefs[P::Resume]?seconds:0));
  retrySaveAt=0;
  lastSaved=GetTickCount64();
}
void seekTo(double seconds) {
  if (!current || stream.opening() || jobs.busy(Task::Playback)) return;
  if (stream.active()) {
    if (auto duration=stream.durationMs()) stream.seekFraction(seconds*1000/duration);
  } else if (auto frames=player.totalFrames()) player.seekFraction(seconds*player.sampleRate()/frames);
}
void tick() {
  samplePlayback();
  if (playbackLog.takeError()) {
    settings.logError=true;
    settings.refresh();
  }
  jobs.poll();
  pollDownloads();
  auto now=GetTickCount64();
  if (detail.feedbackUntil && now>=detail.feedbackUntil) {
    detail.feedback.clear();
    detail.feedbackUntil=0;
    if (details) InvalidateRect(mainWindow,nullptr,FALSE);
  }
  bool paused=!current || (!stream.active() && !player.sampleRate()) || player.paused() || stream.paused() || skipAt || jobs.busy(Task::Playback) || stream.opening();
  g_shell.update(paused);
  bool awake=!paused && prefs[P::Awake];
  if (awake!=keepAwake) {
    SetThreadExecutionState(ES_CONTINUOUS|(awake ? ES_SYSTEM_REQUIRED : 0));
    keepAwake=awake;
  }
  if (settings.deadline && page==Page::Settings) {
    static ULONGLONG lastMinute=0;
    auto minutes=(settings.deadline>now ? settings.deadline-now+59999 : 0)/60000;
    if (lastMinute!=minutes) {settings.refresh();lastMinute=minutes;}
  }
  if (settings.deadline && now>=settings.deadline) {
    settings.deadline=0;
    settings.refresh();
    if (!paused || jobs.busy(Task::Playback) || stream.opening() || skipAt) playOrPause();
    return;
  }
  if (skipAt) {
    if (now>=skipAt) {skipAt=0;step(Advance::Finished);}
    return;
  }
  if (!current) return;
  if (jobs.busy(Task::Playback)) {
    int seconds=sourceCountdown ? sourceCountdown->load() : -1;
    if (seconds>0) status(L"音源限流（429）  "+std::to_wstring(seconds)+L" 秒后重试一次，可取消");
    if (seconds==0) status(L"正在重试   "+titleOf(*current));
    return;
  }
  bool remote=stream.active();
  if (stream.failed()) {trySource(L"Windows 无法播放该音频流，请检查链接有效期或音频格式");return;}
  if (stream.opening()) return;
  if (remote) sourcePlan.previous.reset();
  if (prefs[P::PauseDevice] && !paused && (now>deviceCheck || player.failed())) {
    deviceCheck=now+750;
    auto id=lx::audio::defaultDeviceId();
    if (deviceId!=id) {
      deviceId=id;
      if (remote) stream.setPaused(true);
      else {
        try { remember(); } catch (const std::exception&) { retrySaveAt=now+30000; }
        pendingSeek=player.sampleRate() ? double(player.positionFrames())/player.sampleRate() : elapsedSeconds;
        samplePlayback();
        player.stop();
      }
      SetWindowTextW(controls[Play],L"播放");
      status(L"音频设备已更改，播放已暂停");
      return;
    }
  }
  if (!remote && player.failed()) {playbackFailed(L"解码或音频设备出错");return;}
  if (pendingSeek>0 && remote && stream.durationMs()) {
    if (pendingSeek*1000<stream.durationMs()) seekTo(pendingSeek);
    pendingSeek=0;
  }
  if (remote && textOf(controls[Play])==L"取消") SetWindowTextW(controls[Play],L"暂停");
  auto pos=remote ? stream.positionMs() : player.positionFrames();
  auto total=remote ? stream.durationMs() : player.totalFrames();
  auto rate=remote ? 1000u : player.sampleRate();
  if (remote ? stream.ended() : player.ended()) {
    failedIds.clear();
    if (!playingList.empty()) step(Advance::Finished);
    else resetPlayer();
    return;
  }
  if (!rate) return;
  double elapsed=static_cast<double>(pos)/rate;
  elapsedSeconds=elapsed;
  if (now>=retrySaveAt && (prefs[P::Resume] || prefs[P::AutoPlay]) &&
      (!lastSaved || (prefs[P::Resume] && !paused && now-lastSaved>5000))) {
    try { remember(); }
    catch (...) { retrySaveAt=now+30000; throw; }
  }
  std::wstring label=jobs.busy(Task::Lyrics) ? L"正在读取歌词…" : L"暂无歌词";
  auto index=lyricIndex(g_lyrics,elapsed);
  auto delayed=lyricIndex(g_lyrics,elapsed-.24);
  auto extra=[](const auto& l){return l.extra(prefs[P::Translation],prefs[P::Roman],prefs[P::Swap]);};
  if (index>=0) {
    auto& l=g_lyrics[index];
    label=l.second;
    auto sub=extra(l);
    if (!sub.empty()) label+=L"  ·  "+sub;
  } else if (!g_lyrics.empty()) label=L"♪";
  int desktop=prefs[P::DesktopDelay] && delayed>=0 ? delayed : index;
  double progress=-1;
  if (desktop>=0) {
    auto& l=g_lyrics[desktop];
    double end=desktop+1<int(g_lyrics.size()) ? g_lyrics[desktop+1].first : double(total)/rate;
    if (end>l.first) progress=(elapsed-l.first)/(end-l.first);
    g_shell.setLyrics(l.second,extra(l),l.highlighted(elapsed),!l.words.empty(),progress,
                      desktop+1<int(g_lyrics.size()) ? g_lyrics[desktop+1].second : L"");
  } else g_shell.setLyrics(label);
  int active=prefs[P::Delay] && delayed>=0 ? delayed : index;
  size_t count=active<0 ? 0 : g_lyrics[active].highlighted(elapsed);
  if (active!=detailLine || count!=sungChars) {
    detailLine=active;
    sungChars=count;
    if (details && detail.frozen<0) InvalidateRect(mainWindow,nullptr,FALSE);
  }
  updateClock(timeText(static_cast<unsigned>(elapsed))+L" / "+(total ? timeText(total/rate) : L"--:--"));
  if (remote && lx::core::durationMismatch(current->duration,total/rate)) {
    if (!warnedDuration && activeSource) activeSource->clearCache();
    warnedDuration=true;
    label=L"时长与目录不符  ·  "+label;
  }
  if (label!=textOf(controls[Status])) status(label);
  if (total && GetCapture()!=controls[Seek]) SendMessageW(controls[Seek],TBM_SETPOS,TRUE,static_cast<LPARAM>(1000.0*pos/total));
  g_shell.setTaskbarProgress(pos,total,paused,progress);
}

int popup(Control button, HMENU menu) {
  RECT r{};
  GetWindowRect(controls[button],&r);
  auto choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTALIGN,
                             r.right,r.bottom,0,mainWindow,nullptr);
  DestroyMenu(menu);
  return choice;
}
void showMode() {
  auto title=std::wstring(modeNames.at(static_cast<std::size_t>(playMode)));
  SetWindowTextW(controls[Mode],title.c_str());
  InvalidateRect(controls[Mode],nullptr,TRUE);
}
void chooseMode() {
  auto menu=CreatePopupMenu();
  for (std::size_t i=0;i<modeNames.size();++i)
    AppendMenuW(menu,MF_STRING|(static_cast<std::size_t>(playMode)==i ? MF_CHECKED : 0),i+1,modeNames[i]);
  auto action=popup(Mode,menu);
  if (!action) return;
  auto selected=static_cast<PlayMode>(action-1);
  library->setPlayMode(selected);
  playMode=selected;
  playback.reset();
  showMode();
}
void sortList() {
  auto menu=CreatePopupMenu();
  constexpr std::array fields{L"歌曲名",L"专辑名",L"艺术家",L"时长",L"歌曲来源"};
  for (std::size_t i=0;i<fields.size();++i) {
    auto sub=CreatePopupMenu();
    AppendMenuW(sub,MF_STRING,2*i+1,L"正序");
    AppendMenuW(sub,MF_STRING,2*i+2,L"倒序");
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(sub),fields[i]);
  }
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING,11,L"随机排列整个歌单");
  AppendMenuW(menu,MF_STRING,12,L"补读本地歌曲的缺失信息");
  auto action=popup(SortList,menu);
  if (!action) return;
  auto selected=selectedTrack() ? selectedTrack()->id : std::string{};
  if (action==12) library->fillLocalTags(activeList);
  else {
    using lx::core::SortField;
    using lx::core::SortDirection;
    auto field=action==11 ? SortField::Title : static_cast<SortField>((action-1)/2);
    auto direction=action==11 ? SortDirection::Random :
                   action%2 ? SortDirection::Ascending : SortDirection::Descending;
    library->sort(activeList,field,direction);
  }
  reloadTracks(selected);
}
void exportList() {
  auto menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,1,L"导出当前歌单");
  AppendMenuW(menu,MF_STRING,2,L"导出全部歌单");
  int action=popup(ExportList,menu);
  if (!action) return;
  auto path=chooseBackupPath(mainWindow,action==1 ? listTitle : L"");
  if (path.empty()) return;
  library->exportFile(path,action==1 ? activeList : "");
  MessageBoxW(mainWindow,L"歌单已导出，文件中仅包含歌曲信息和路径。",L"LX Music Light",MB_ICONINFORMATION);
}

void onlineError(const std::string& error) {
  MessageBoxW(mainWindow,toWide(error).c_str(),L"在线音乐",MB_ICONWARNING);
}
void showSource() {
  auto name=library->option("online.name");
  SetWindowTextW(controls[Sources],name.empty() ? L"音源设置" : (L"音源  ·  "+toWide(name)).c_str());
  InvalidateRect(controls[Sources],nullptr,TRUE);
}
void cancelSourceJobs() {
  sourcePlan={};
  activeSource.reset();
  fallbackSources.clear();
  if (jobs.busy(Task::Playback) || stream.opening()) resetPlayer();
  if (downloads.size()) {
    downloads.cancel();
    SetWindowTextW(controls[Download],L"下载");
    status(L"已取消下载");
    updateActions();
  }
}
void retryPlayback() {
  if (!lastFailure) return;
  auto retry=*lastFailure;
  if (retry.list!="@search" && library->onlineMetadata(retry.track.id).empty()) {
    lastFailure.reset();
    status(L"原歌曲已移出歌单，请重新选择");
    return;
  }
  // A manual retry starts a new chain even during the auto-skip delay.
  failedIds.clear();
  playTrack(retry.track,retry.list);
}
void sourceMenu() {
  auto active=library->option("online.name"),q=quality();
  auto names=library->sourceNames();
  auto menu=CreatePopupMenu();
  if (lastFailure) {
    AppendMenuW(menu,MF_STRING,5,L"查看上次播放错误…");
    if (!names.empty()) {
      auto retry=CreatePopupMenu();
      for (std::size_t i=0;i<names.size();++i) {
        auto label=toWide(names[i]);
        std::replace(label.begin(),label.end(),L'&',L'＆');
        AppendMenuW(retry,MF_STRING|(names[i]==active?MF_CHECKED:0),100+2*i+1,label.c_str());
      }
      AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(retry),L"选择音源并重试播放");
    }
    AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  }
  AppendMenuW(menu,MF_STRING,1,L"导入本地音源脚本 (.js)");
  AppendMenuW(menu,MF_STRING|(names.size()<2?MF_GRAYED:0),6,L"音源优先级排序…");
  AppendMenuW(menu,MF_STRING|(prefs[P::PlayFallback]?MF_CHECKED:0),7,L"播放失败时按优先级自动换源");
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  for (std::size_t i=0;i<names.size();++i) {
    auto label=toWide(names[i]);
    std::replace(label.begin(),label.end(),L'&',L'＆');
    label=std::to_wstring(i+1)+L"   "+label;
    AppendMenuW(menu,MF_STRING|(names[i]==active?MF_CHECKED:0),100+2*i,label.c_str());
  }
  if (!active.empty()) {
    AppendMenuW(menu,MF_STRING,2,L"停用音源");
    AppendMenuW(menu,MF_STRING,3,L"移除当前音源");
  }
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  auto audioMenu=CreatePopupMenu();
  for (std::size_t i=0;i<qualities.size();++i)
    AppendMenuW(audioMenu,MF_STRING|(q==qualities[i]?MF_CHECKED:0),10+i,qualityNames[i]);
  AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(audioMenu),L"播放与下载音质");
  if (downloads.size()) AppendMenuW(menu,MF_STRING,4,L"取消全部下载");
  auto choice=popup(Sources,menu);
  if (choice==6) {
    if (chooseSourceOrder(mainWindow,names)) {
      library->setSourceOrder(names);
      showSource();
    }
    return;
  }
  if (choice==7) {changeSetting(P::PlayFallback,!prefs[P::PlayFallback]);return;}
  if (choice==5 && lastFailure) {
    auto details=lastFailure->details;
    MessageBoxW(mainWindow,details.c_str(),L"在线播放失败",MB_ICONWARNING);
    return;
  }
  if (choice==1) {
    auto files=chooseFiles(mainWindow,Pick::Script);
    if (files.empty()) return;
    auto path=files.front();
    if (fs::file_size(path)>1024*1024) throw std::runtime_error("音源脚本超过 1 MiB");
    auto name=lx::storage::utf8Path(path.filename());
    auto question=L"导入并启用「"+path.filename().wstring()+
      L"」？\n\n只使用你信任并有权使用的音源。播放和下载时，脚本可向外部服务发送歌曲信息和网络请求。同名脚本将被替换。";
    if (MessageBoxW(mainWindow,question.c_str(),L"自定义音源",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) return;
    std::ifstream f(path,std::ios::binary);
    std::string code((std::istreambuf_iterator<char>(f)),{});
    jobs.start(Task::Import,[script=online::Script{name,std::move(code)}](std::stop_token) {
      auto sources=online::inspect(script);
      return [script,sources] {
        cancelSourceJobs();
        library->setOption("online.script."+script.name,script.code);
        library->setOption("online.name",script.name);
        showSource();
        auto info=L"音源已启用。离线初始化通过，声明支持 "+toWide(sources)+L"。\n可用性取决于音源服务和授权。";
        MessageBoxW(mainWindow,info.c_str(),L"自定义音源",MB_ICONINFORMATION);
      };
    },onlineError);
    return;
  }
  if (choice==2) library->setOption("online.name","");
  if (choice==3 && MessageBoxW(mainWindow,L"移除保存的脚本副本？原文件不受影响。若有其他音源，下一优先级将成为首选。",
      L"音源设置",MB_YESNO|MB_DEFBUTTON2)==IDYES) library->removeSource(active);
  if (choice==4) {downloads.cancel();SetWindowTextW(controls[Download],L"下载");status(L"已取消下载");}
  if (choice>=100 && valid((choice-100)/2,names.size())) {
    auto it=names.begin()+(choice-100)/2;
    std::rotate(names.begin(),it,it+1);
    library->setSourceOrder(names,true);
  }
  if (valid(choice-10,qualities.size())) changeSetting(P::Quality,choice-10);
  if (library->option("online.name")!=active) cancelSourceJobs();
  showSource();
  if (choice>=100 && (choice&1)) retryPlayback();
}
void runSearch(unsigned page) {
  if (!onlineView) return;
  auto query=browse==Browse::Detail ? detailId : textOf(controls[Search]);
  if (query.find_first_not_of(L" \t\r\n")==std::wstring::npos) {
    SetFocus(controls[Search]);
    return;
  }
  auto id=browse==Browse::Detail ? "wy-list" : browse==Browse::Playlists ? "wy-lists" : platformIds[platform-Combined];
  jobs.start(Task::Search,[id,page,query=utf8(query)](std::stop_token stop) {
    auto found=online::searchPage(id,query,page,[stop](const auto& req){return online::request(req,stop);},stop);
    return [found=std::move(found)]() mutable {
      results=std::move(found.tracks);
      searchMessage=results.empty() ? L"本页没有结果" : L"";
      if (!found.unavailable.empty()) {
        std::wstring missing;
        for (const auto& source:found.unavailable) {
          if (!missing.empty()) missing+=L"、";
          missing+=platformName(source);
        }
        searchMessage=missing+L" 暂不可用";
      }
      if (onlineView) filter();
    };
  },[](const std::string& error){
    searchMessage=toWide(error);
    if (onlineView) filter();
  });
  if (browse==Browse::Playlists) listPage=page;
  searchPage=page;
  results.clear();
  searchMessage=L"正在搜索…";
  filter();
}
bool storeInList(const Track& track,const std::string& dest) {
  if (track.id.starts_with("dl:")) return library->addFiles(dest,{fs::path(toWide(track.filePath))})!=0;
  if (!track.onlineJson.empty()) return library->saveOnline(dest,track.onlineJson);
  return library->copyTrack(track.id,dest);
}
void addToList(Track track,lx::storage::Playlist dest) {
  bool added=storeInList(track,dest.id);
  if (added && dest.id==activeList) reloadTracks();
  if (added && dest.id==playingList) playback.reset();
  auto result=(added ? L"已添加到「" : L"未添加或已存在于「")+toWide(dest.name)+L"」";
  MessageBoxW(mainWindow,result.c_str(),L"我的列表",MB_ICONINFORMATION);
}
void chooseDestination(Track track,const std::string& origin) {
  // The menu runs a nested message loop. Keep the original song and list IDs
  // even if playback advances or a keyboard shortcut modifies the library.
  auto destinations=lists;
  auto menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,destinations.size()+1,L"新建歌单并添加…");
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  for (std::size_t i=0;i<destinations.size();++i) {
    auto label=toWide(destinations[i].name);
    std::replace(label.begin(),label.end(),L'&',L'＆');
    AppendMenuW(menu,MF_STRING|(destinations[i].id==origin ? MF_GRAYED:0),i+1,label.c_str());
  }
  POINT pt{}; GetCursorPos(&pt);
  int selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWindow,nullptr)-1;
  DestroyMenu(menu);
  if (selected==static_cast<int>(destinations.size())) {
    auto name=chooseName(mainWindow,L"");
    if (name.empty()) return;
    auto previous=activeList;
    auto id=library->create(utf8(name));
    library->select(previous);
    reloadLists();
    addToList(track,{id,utf8(name)});
  } else if (valid(selected,destinations.size())) addToList(track,destinations[selected]);
}
void collectResult() {
  if (selectedTrack()) chooseDestination(*selectedTrack(),page==Page::Library?activeList:"");
}
void pollDownloads() {
  if (!downloads.size()) return;
  auto count=downloads.size();
  downloads.poll(prefs[P::Concurrent]+1,[](const DownloadResult& r) {
    downloadStatus=(r.path.empty()?L"已跳过同名文件  ":L"下载完成  ")+titleOf(r.song);
    if (!r.path.empty()) {
      library->recordDownload(r.song,r.path);
      if (page==Page::Downloads && IsWindow(mainWindow)) {downloaded=library->downloads();filter();}
    }
    if (!r.warning.empty()) downloadStatus=r.warning;
  },[](const std::string& e){downloadStatus=L"下载失败  "+toWide(e);});
  if (count!=downloads.size() && IsWindow(mainWindow)) {
    updateActions();
    if (!current) status(downloadStatus);
    InvalidateRect(mainWindow,nullptr,FALSE);
  }
}
void downloadTrack(Track track) {
  if (!prefs[P::Downloads]) throw std::runtime_error("下载功能已关闭");
  auto names=sourceOrder(prefs[P::Fallback]);
  track.onlineJson=metadata(track);
  if (prefs.dir.empty()) changeSetting(P::Directory,0);
  if (prefs.dir.empty()) return;
  auto name=!onlineView ? listTitle : browse==Browse::Detail ? detailName : L"在线搜索";
  DownloadRequest request{track,prefs,name,{}};
  for (auto& source:names) request.sources.push_back(sourceSession(source));
  downloads.push([request=std::move(request)](std::stop_token stop) {
    return saveDownload(request,stop,[stop](const auto& req){return online::request(req,stop);},
      [stop](const auto& url,const auto& sink){ online::transfer(url,sink,stop); });
  });
  downloadStatus=L"已加入下载队列  "+titleOf(track);
  if (!current) status(downloadStatus);
  updateActions();
  InvalidateRect(mainWindow,nullptr,FALSE);
}
void showPage(Page target) {
  if (details) showDetails(false);
  if (page==target) return;
  queries[static_cast<int>(page)]=textOf(controls[Search]);
  visible.clear();
  page=target;
  onlineView=page==Page::Online;
  if (page==Page::Downloads) downloaded=library->downloads();
  if (page==Page::Library) reloadLists();
  SetWindowTextW(controls[Search],queries[static_cast<int>(page)].c_str());
  resize();
  filter();
  if (layout.box[Search].w) SetFocus(controls[Search]);
}
void switchBrowse(Browse target,unsigned number=1) {
  jobs.cancel(Task::Search);
  browse=target;
  results.clear();
  searchMessage.clear();
  searchPage=number;
  resize();
  filter();
  runSearch(number);
}
void openPlaylist(const Track& item) {
  if (!item.songId.starts_with("list_")) return;
  detailId=toWide(item.songId.substr(5));
  detailName=titleOf(item);
  switchBrowse(Browse::Detail);
}
void revealDownloaded() {
  auto t=selectedTrack();
  if (!t) return;
  auto pidl=ILCreateFromPathW(toWide(t->filePath).c_str());
  auto hr=pidl ? SHOpenFolderAndSelectItems(pidl,0,nullptr,0) : E_FAIL;
  if (pidl) ILFree(pidl);
  if (FAILED(hr)) throw std::runtime_error("找不到下载文件");
}
void command(Control id, int event) {
  if (id==Lists && event==LBN_SELCHANGE) {
    int index=selection(Lists);
    if (valid(index,lists.size()) && (onlineView || lists[index].id!=activeList)) {
      library->select(lists[index].id);
      reloadLists();
    }
  } else if (id==Songs) {
    updateActions();
    if (event==LBN_DBLCLK) {
      if (auto t=selectedTrack()) {if (browsingLists()) openPlaylist(*t); else playDisplayed(*t);}
    }
  } else if (id==Search && event==EN_CHANGE) {
    if (!onlineView) filter();
  }
  else if (event==BN_CLICKED) {
    if (id>=Combined && id<=MG) {
      platform=id;
      for (int i=Combined;i<=MG;++i) InvalidateRect(controls[i],nullptr,TRUE);
      jobs.cancel(Task::Search);
      results.clear();
      searchMessage.clear();
      searchPage=1;
      filter();
      runSearch(1);
      return;
    }
    if (id>=ModeLoop && id<=ModeStop) {
      auto next=static_cast<PlayMode>(id-ModeLoop);
      library->setPlayMode(next);
      playMode=next;
      playback.reset();
      showMode();
      hideFlyout();
      return;
    }
    switch (id) {
      case Discover: showPage(Page::Online); break;
      case LibraryTab: showPage(Page::Library); break;
      case DownloadsTab: showPage(Page::Downloads); break;
      case SettingsTab: showPage(Page::Settings); break;
      case TrackTab: switchBrowse(Browse::Tracks); break;
      case PlaylistTab: switchBrowse(Browse::Playlists); break;
      case Back: switchBrowse(Browse::Playlists,listPage); break;
      case OpenDir: revealDownloaded(); break;
      case Speaker: openFlyout(Speaker); break;
      case LyricButton: toggleDesktop(); break;
      case More: {
        auto menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,Rename,L"重命名歌单");
        AppendMenuW(menu,MF_STRING,Duplicates,L"歌曲去重…");
        AppendMenuW(menu,MF_STRING,DeleteList,L"删除歌单…");
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        for (auto op:{Up,Down,Remove})
          AppendMenuW(menu,MF_STRING|(IsWindowEnabled(controls[op]) ? 0:MF_GRAYED),op,textOf(controls[op]).c_str());
        if (auto op=popup(More,menu)) command(static_cast<Control>(op),BN_CLICKED);
        break;
      }
      case Sources: sourceMenu(); break;
      case Status:
        if (current) showDetails(!details);
        else if (lastFailure) {
          auto details=lastFailure->details;
          MessageBoxW(mainWindow,details.c_str(),L"在线播放失败",MB_ICONWARNING);
        }
        break;
      case Submit: runSearch(1); break;
      case Collect: collectResult(); break;
      case Download:
        if (page==Page::Downloads && downloads.size()) {
          downloadStatus=L"已取消下载";
          downloads.cancel();
          SetWindowTextW(controls[Download],L"下载");
          status(L"已取消下载");
          InvalidateRect(mainWindow,nullptr,FALSE);
          updateActions();
        } else if (selectedTrack()) downloadTrack(*selectedTrack());
        break;
      case PrevPage: if (searchPage>1) runSearch(searchPage-1); break;
      case NextPage: if (searchPage<999) runSearch(searchPage+1); break;
      case Mode: chooseMode(); break;
      case SortList: sortList(); break;
      case ExportList: exportList(); break;
      case Duplicates: {
        auto ids=chooseDuplicates(mainWindow,songs);
        if (ids.empty()) break;
        library->removeTracks(activeList,ids);
        if (current && std::find(ids.begin(),ids.end(),current->id)!=ids.end()) resetPlayer();
        reloadTracks();
        break;
      }
      case Create:
      case Rename: {
        auto value=chooseName(mainWindow,id==Rename ? listTitle : L"");
        if (value.empty()) break;
        if (id==Rename) library->rename(activeList,utf8(value));
        else library->create(utf8(value));
        reloadLists();
        break;
      }
      case DeleteList: {
        auto question=L"删除歌单“"+listTitle+L"”及其中的所有记录？\n本地音频文件将保留。";
        if (MessageBoxW(mainWindow,question.c_str(),L"删除歌单",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES) {
          library->erase(activeList);
          if (playingList==activeList) resetPlayer();
          reloadLists();
        }
        break;
      }
      case Import: {
        auto files=chooseFiles(mainWindow,Pick::Backup);
        if (!files.empty()) {
          library->importFile(files.front());
          reloadLists();
        }
        break;
      }
      case Add:
      case Control::Folder: {
        auto files=chooseFiles(mainWindow,id==Add ? Pick::Audio : Pick::Directory);
        if (files.empty()) break;
        auto added=library->addFiles(activeList,files);
        SetWindowTextW(controls[Search],L"");
        reloadTracks();
        if (!added) MessageBoxW(mainWindow,L"没有可添加的新歌曲，重复或不可用的文件已跳过。",L"LX Music Light",MB_ICONINFORMATION);
        else if (!current) status(L"已添加 "+std::to_wstring(added)+L" 首歌曲");
        break;
      }
      case Remove:
      case Up:
      case Down: {
        auto t=selectedTrack();
        if (!t) break;
        auto key=t->id;
        if (id==Remove && page==Page::Downloads) {
          library->forgetDownload(key);
          downloaded=library->downloads();
          filter();
        } else if (id==Remove) {
          auto question=L"将“"+titleOf(*t)+L"”移出此歌单？\n本地音频文件将保留。";
          if (MessageBoxW(mainWindow,question.c_str(),L"移除歌曲",MB_YESNO|MB_DEFBUTTON2)==IDYES) {
            library->removeTrack(activeList,key);
            if (current && current->id==key) resetPlayer();
            reloadTracks();
          }
        } else if (!GetWindowTextLengthW(controls[Search])) {
          library->moveTrack(activeList,key,id==Up ? -1 : 1);
          reloadTracks(key);
        }
        break;
      }
      case Previous: failedIds.clear();step(Advance::Previous); break;
      case Next: failedIds.clear();step(Advance::Next); break;
      case Play: playOrPause(); break;
      default: break;
    }
  }
}

void songMenu(LPARAM coordinates) {
  HWND box=controls[Songs];
  POINT pt{GET_X_LPARAM(coordinates),GET_Y_LPARAM(coordinates)};
  if (pt.x==-1 && pt.y==-1) {
    RECT row{};
    if (SendMessageW(box,LB_GETITEMRECT,selection(Songs),reinterpret_cast<LPARAM>(&row))==LB_ERR) return;
    pt={row.left+px(54),row.bottom};
    ClientToScreen(box,&pt);
  } else {
    POINT local=pt;
    ScreenToClient(box,&local);
    auto hit=SendMessageW(box,LB_ITEMFROMPOINT,0,MAKELPARAM(local.x,local.y));
    RECT row{};
    if (HIWORD(hit) || SendMessageW(box,LB_GETITEMRECT,LOWORD(hit),reinterpret_cast<LPARAM>(&row))==LB_ERR ||
        !PtInRect(&row,local)) return;
    SendMessageW(box,LB_SETCURSEL,LOWORD(hit),0);
    updateActions();
  }
  if (!selectedTrack()) return;
  if (browsingLists()) {openPlaylist(*selectedTrack());return;}
  auto menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,1,L"播放");
  if (page!=Page::Library || lists.size()>1) {
    auto destinations=CreatePopupMenu();
    for (std::size_t i=0;i<lists.size();++i) {
      if (page==Page::Library && lists[i].id==activeList) continue;
      auto name=toWide(lists[i].name);
      for (std::size_t at=0; (at=name.find(L'&',at))!=std::wstring::npos; at+=2) name.insert(at,1,L'&');
      AppendMenuW(destinations,MF_STRING,10+i,name.c_str());
    }
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(destinations),onlineView ? L"收藏到歌单" : L"添加到其他歌单");
  }
  if (prefs[P::Downloads] && selectedTrack()->source!="local") AppendMenuW(menu,MF_STRING,3,L"通过音源下载…");
  if (!onlineView) AppendMenuW(menu,MF_STRING,2,page==Page::Downloads?L"移除记录（保留文件）":L"从歌单移除");
  int action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWindow,nullptr);
  DestroyMenu(menu);
  if (action==1) command(Songs,LBN_DBLCLK);
  if (action==2) command(Remove,BN_CLICKED);
  if (action==3 && selectedTrack()) downloadTrack(*selectedTrack());
  if (action>=10 && valid(action-10,lists.size()) && selectedTrack()) {
    addToList(*selectedTrack(),lists[action-10]);
  }
}

void tray(HWND hwnd, LPARAM message) {
  if (message==WM_LBUTTONUP) {ShowWindow(hwnd,SW_RESTORE);SetForegroundWindow(hwnd);}
  if (message!=WM_RBUTTONUP) return;
  POINT point{};
  GetCursorPos(&point);
  HMENU menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,5,L"显示主窗口");
  AppendMenuW(menu,MF_STRING,1,L"显示 / 隐藏桌面歌词");
  AppendMenuW(menu,MF_STRING | (current && netLyrics ? 0 : MF_GRAYED),4,L"搜索歌词");
  AppendMenuW(menu,MF_STRING,3,L"清理歌词缓存");
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING,2,L"退出");
  SetForegroundWindow(hwnd);
  int action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,hwnd,nullptr);
  DestroyMenu(menu);
  if (action==1) toggleDesktop();
  if (action==2) requestExit();
  if (action==5) {ShowWindow(hwnd,SW_RESTORE);SetForegroundWindow(hwnd);}
  if (action==3) { clearLyricsCache(); g_shell.setLyrics(L"歌词缓存已清理"); }
  if (action==4 && current && netLyrics) refreshLyrics(true);
}

// Render text only inside its own column. Coordinates passed to the drawing helpers are in DIPs.
void label(HDC dc, Box b, const std::wstring& text, HFONT font, COLORREF color, UINT alignment=DT_LEFT) {
  if (b.w<=0 || text.empty()) return;
  auto old=SelectObject(dc,font);
  SetBkMode(dc,TRANSPARENT);
  SetTextColor(dc,color);
  auto rect=bounds(b);
  DrawTextW(dc,text.c_str(),-1,&rect,alignment|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
  SelectObject(dc,old);
}
// Keep short labels readable in fixed-width columns even at the largest UI font size.
HFONT fitLabel(HDC dc,int width,const std::wstring& text,HFONT preferred) {
  auto old=SelectObject(dc,preferred);
  SIZE size{};
  GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&size);
  SelectObject(dc,old);
  return size.cx<=px(width) ? preferred : compactFont;
}
void fill(HDC dc, RECT r, COLORREF color) {
  SetDCBrushColor(dc,color);
  FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
void rounded(HDC dc, RECT rect, COLORREF color, int radius) {
  auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
  auto oldBrush=SelectObject(dc,GetStockObject(DC_BRUSH));
  SetDCBrushColor(dc,color);
  RoundRect(dc,rect.left,rect.top,rect.right+1,rect.bottom+1,px(radius),px(radius));
  SelectObject(dc,oldPen);
  SelectObject(dc,oldBrush);
}
void icon(HDC dc,Control id,Box box,COLORREF color,int size=21,int variant=0) {
  glyph(dc,id,bounds({box.x+(box.w-size)/2,box.y+(box.h-size)/2,size,size}),color,variant);
}
void columns(HDC dc,int x,int y,int w,int h,const Track* t=nullptr,unsigned number=0) {
  bool playing=t && current && t->id==current->id;
  bool wide=w>=540;
  bool group=browsingLists();
  int action=x+w-78,time=action-65;
  int start=x+42,space=time-start;
  int artist=start+space*(wide ? 43 : 64)/100,album=start+space*70/100;
  auto secondary=settings.wallpaper.image ? RGB(56,75,69) : muted;
  auto emphasis=settings.wallpaper.image ? RGB(0,91,62) : ink;
  auto color=playing ? emphasis : (t ? primary : secondary);
  auto font=t ? normalFont : smallFont;
  if (playing) icon(dc,Lists,{x,y,36,h},accent,15);
  else label(dc,{x,y,36,h},t ? std::to_wstring(number):L"#",smallFont,secondary,DT_CENTER);
  int tag=t && !group && w>=475 ? 44 : 0;
  auto title=t ? titleOf(*t) : group ? L"歌单名称" : L"歌曲名";
  label(dc,{start,y,artist-start-10-tag,h},title,font,color);
  if (tag) {
    SIZE measure{};
    auto old=SelectObject(dc,font);
    GetTextExtentPoint32W(dc,title.c_str(),static_cast<int>(title.size()),&measure);
    SelectObject(dc,old);
    int tx=std::min(artist-10-tag,start+dp(measure.cx)+7);
    auto source=platformName(t->source);
    label(dc,{tx,y,tag,h},source,fitLabel(dc,tag,source,smallFont),emphasis);
  }
  label(dc,{artist,y,(wide ? album:time)-artist-10,h},t ? toWide(t->artist) : group ? L"创建者":L"艺术家",font,color);
  if (wide) label(dc,{album,y,time-album-10,h},t ? toWide(t->album) : group ? L"来源":L"专辑名",font,color);
  label(dc,{time,y,61,h},t ? toWide(t->duration):group ? L"曲目":L"时长",font,t ? secondary:color,DT_CENTER);
  if (!t) label(dc,{action,y,78,h},L"操作",smallFont,secondary,DT_CENTER);
  else if (group) icon(dc,NextPage,{action,y,78,h},accent,18);
  else {
    icon(dc,Songs,{action,y,39,h},accent,18);
    icon(dc,Collect,{action+39,y,39,h},accent,19);
  }
}
void showDetails(bool show) {
  details=show && current.has_value();
  dragLine=-1;
  detail={};
  resize();
  SetFocus(mainWindow);
}
constexpr int lyricGap=65;
std::array<std::wstring,3> detailInfo() {
  return {titleOf(*current),toWide(current->artist),toWide(current->album)};
}
void copyDetail(const std::wstring& value,const wchar_t* name) {
  if (value.empty()) return;
  copyText(mainWindow,value);
  detail.feedback=std::wstring(L"已复制")+name;
  detail.feedbackUntil=GetTickCount64()+1800;
  InvalidateRect(mainWindow,nullptr,FALSE);
}
bool detailClick(int x,int y,bool context) {
  DetailLayout frame(layout);
  if (context) {
    constexpr const wchar_t* names[]{L"歌曲名",L"艺术家",L"专辑名"};
    for (int i=0;i<3;++i) if (frame.fields[i].contains(x,y)) {
      copyDetail(detailInfo()[i],names[i]);
      return true;
    }
    int row=detail.lineAt(x,y);
    if (frame.lyrics.contains(x,y) && valid(row,g_lyrics.size()))
      copyDetail(lyricText(g_lyrics,prefs,row),L"此行歌词");
    return true;
  }
  if (frame.close.contains(x,y)) {showDetails(false);return true;}
  for (int i=0;i<4;++i) if (frame.actions[i].contains(x,y)) {
    if (i==3) {chooseDestination(*current,playingList);return true;}
    if (g_lyrics.empty()) return true;
    detail.feedback.clear();
    if (i==0) copyDetail(lyricText(g_lyrics,prefs),L"全部歌词");
    if (i==1) detail.freeze(detailLine,sungChars);
    if (i==2) detail.left=!detail.left;
    InvalidateRect(mainWindow,nullptr,FALSE);
    return true;
  }
  return false;
}
void paintDetails(HDC target) {
  auto area=bounds({Layout::rail,0,layout.right+20-Layout::rail,layout.footer-5});
  if (!RectVisible(target,&area)) return;
  HDC dc=CreateCompatibleDC(target);
  HBITMAP bitmap=CreateCompatibleBitmap(target,area.right,area.bottom);
  auto old=SelectObject(dc,bitmap);
  fill(dc,area,background);
  settings.wallpaper.paint(dc,prefs);
  detail.paint(dc,layout,dpi,normalFont,smallFont,boldFont,titleFont,cover.get(),bool(settings.wallpaper.image),
               detailInfo(),g_lyrics,prefs,
               dragLine>=0?dragLine:detailLine,sungChars,dragLine>=0,
               jobs.busy(Task::Lyrics)?L"正在读取歌词…":L"暂无同步歌词");
  BitBlt(target,area.left,0,area.right-area.left,area.bottom,dc,area.left,0,SRCCOPY);
  SelectObject(dc,old);
  DeleteObject(bitmap);
  DeleteDC(dc);
}
void paint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc=BeginPaint(hwnd,&ps);
  RECT r{}; GetClientRect(hwnd,&r);
  int h=dp(r.bottom),left=layout.left,right=layout.right;
  if (!details) {
    fill(dc,r,background);
    settings.wallpaper.paint(dc,prefs);
  }
  fill(dc,bounds({0,0,Layout::rail,h}),railColor);
  DrawIconEx(dc,px(15),px(7),lightIcon(48),px(36),px(36),0,nullptr,DI_NORMAL);
  label(dc,{0,42,Layout::rail,23},L"Light 版",compactFont,ink,DT_CENTER);
  fill(dc,bounds({Layout::rail,layout.footer,right+20-Layout::rail,82}),footer);
  if (details && current) paintDetails(dc);
  else {
    if (page==Page::Library) {
      fill(dc,bounds({Layout::rail,0,layout.side-Layout::rail,layout.footer-5}),sidebar);
      label(dc,{Layout::rail+15,12,layout.side-Layout::rail-86,46},L"我的列表",normalFont,primary);
      label(dc,{left,62,right-left-105,36},listTitle,boldFont,primary);
      label(dc,{right-102,62,98,36},std::to_wstring(visible.size())+L" 首",smallFont,muted,DT_RIGHT);
    } else if (page==Page::Downloads) {
      label(dc,{left,62,100,36},L"我的下载",boldFont,primary);
      label(dc,{left+105,62,right-left-245,36},downloadStatus,smallFont,ink);
      label(dc,{right-136,62,132,36},downloads.size()?std::to_wstring(downloads.size())+L" 个任务":std::to_wstring(visible.size())+L" 首",smallFont,muted,DT_RIGHT);
    } else if (page==Page::Online) {
      if (downloads.size() && browse==Browse::Tracks)
        label(dc,{layout.box[Submit].right()+8,18,right-layout.box[Submit].right()-49,36},
          std::to_wstring(downloads.size())+L" 个下载任务",smallFont,ink);
      if (browse!=Browse::Tracks)
        label(dc,{left,62,right-left-264,36},browsingLists()?L"网易云音乐 · 公开歌单":detailName,boldFont,primary);
      if (browse==Browse::Detail)
        label(dc,{left+218,18,right-left-274,36},L"返回搜索结果",smallFont,muted);
      int start=browse==Browse::Tracks ? layout.box[MG].right()+8 : right-255;
      if (browse!=Browse::Tracks || right-start>215) {
        auto info=L"第 "+std::to_wstring(searchPage)+L" 页";
        if (!results.empty() && !searchMessage.empty()) info+=L"   "+searchMessage;
        label(dc,{start,62,right-start-160,36},info,smallFont,muted,DT_CENTER);
      }
    } else {
      label(dc,{left+4,17,right-left-8,42},L"设置",titleFont,primary);
    }
    if (auto b=layout.box[Search]; b.w) {
      rounded(dc,bounds(b),panel,16);
      if (!onlineView) icon(dc,Discover,{b.x+4,b.y,32,b.h},accent,18);
    }
    if (page!=Page::Settings) {
      RECT list{};GetClientRect(controls[Songs],&list);
      int width=dp(list.right);
      columns(dc,left,103,width,36);
      fill(dc,bounds({left,139,right-left,1}),lineColor);
    }
  }
  auto b=layout.art;
  if (cover) {
    BITMAP bmp{};GetObjectW(cover.get(),sizeof(bmp),&bmp);
    HDC src=CreateCompatibleDC(dc);
    auto old=SelectObject(src,cover.get());
    int saved=SaveDC(dc);
    auto rect=bounds(b);
    HRGN clip=CreateRoundRectRgn(rect.left,rect.top,rect.right+1,rect.bottom+1,px(12),px(12));
    ExtSelectClipRgn(dc,clip,RGN_AND);
    SetStretchBltMode(dc,HALFTONE);
    SetBrushOrgEx(dc,0,0,nullptr);
    StretchBlt(dc,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,src,0,0,bmp.bmWidth,bmp.bmHeight,SRCCOPY);
    RestoreDC(dc,saved);
    DeleteObject(clip);
    SelectObject(src,old);
    DeleteDC(src);
  } else {
    rounded(dc,bounds(b),highlight,14);
    icon(dc,Status,b,accent,36);
  }
  label(dc,layout.clock,clockLabel,fitLabel(dc,layout.clock.w,clockLabel,normalFont),muted,DT_CENTER);
  EndPaint(hwnd,&ps);
}
void drawItem(const DRAWITEMSTRUCT& d) {
  auto dc=d.hDC;
  auto id=static_cast<Control>(d.CtlID-baseId);
  bool chosen=d.itemState&ODS_SELECTED;
  int w=dp(d.rcItem.right-d.rcItem.left),h=dp(d.rcItem.bottom-d.rcItem.top),y=dp(d.rcItem.top);
  Box b{0,0,w,h};
  if (id==Lists && d.itemID<lists.size()) {
    fill(dc,d.rcItem,sidebar);
    if (chosen) rounded(dc,d.rcItem,highlight,14);
    label(dc,{13,y,w-25,h},toWide(lists[d.itemID].name),normalFont,chosen?ink:primary);
    return;
  }
  if (id==Songs && d.itemID<visible.size() && visible[d.itemID]<displayed().size()) {
    auto& song=displayed()[visible[d.itemID]];
    bool hot=static_cast<int>(d.itemID)==hoverRow;
    fill(dc,d.rcItem,chosen ? highlight : hot ? panel : background);
    if (!chosen && !hot && settings.wallpaper.image) {
      int saved=SaveDC(dc);
      if (saved) {
        IntersectClipRect(dc,d.rcItem.left,d.rcItem.top,d.rcItem.right,d.rcItem.bottom);
        settings.wallpaper.paint(dc,prefs,d.hwndItem);
        RestoreDC(dc,saved);
      }
    }
    columns(dc,0,y,w,h,&song,d.itemID+1);
    return;
  }
  if (d.CtlType!=ODT_BUTTON) return;
  auto title=textOf(d.hwndItem);
  bool hot=hovered==id || chosen;
  bool disabled=d.itemState&ODS_DISABLED;
  auto tint=disabled ? RGB(180,198,191) : hot ? ink : accent;
  bool nav=id>=Discover && id<=SettingsTab;
  bool setting=page==Page::Settings && id==Sources;
  fill(dc,d.rcItem,nav ? railColor : (id==Import || id==Create) ? sidebar : background);
  if (!nav && id!=Import && id!=Create && id<Songs) settings.wallpaper.paint(dc,prefs,d.hwndItem);
  if (nav) {
    bool active=(id==Discover && onlineView) || (id==LibraryTab && page==Page::Library) ||
       (id==DownloadsTab && page==Page::Downloads) || (id==SettingsTab && page==Page::Settings);
    if (active || hot) fill(dc,d.rcItem,active ? RGB(201,239,221) : highlight);
    if (active) fill(dc,bounds({0,5,3,h-10}),accent);
    icon(dc,id,b,active?ink:tint,25);
  } else if (setting) {
    rounded(dc,d.rcItem,hot ? highlight:sidebar,16);
    label(dc,{12,0,w-52,h},title,normalFont,ink);
    icon(dc,NextPage,{w-40,0,36,h},tint,17);
  } else if (id==Status) {
    std::wstring song=current ? titleOf(*current) : lastFailure ? L"播放失败" : L"未在播放";
    if (current && !current->artist.empty()) song+=L"  -  "+toWide(current->artist);
    label(dc,{0,3,w,26},song,normalFont,primary);
    label(dc,{0,30,w,25},title,smallFont,current?ink:muted);
  } else if (id==Flyout) {
    rounded(dc,d.rcItem,lineColor,16);
    rounded(dc,bounds({1,1,w-2,h-2}),background,16);
  } else {
    bool tab=(id>=Combined && id<=MG) || id==TrackTab || id==PlaylistTab;
    bool active=id==platform || (id==TrackTab && browse==Browse::Tracks) ||
      (id==PlaylistTab && browse!=Browse::Tracks) || (id==LyricButton && g_shell.lyricsVisible()) ||
      (id>=ModeLoop && id<=ModeStop && id-ModeLoop==static_cast<int>(playMode));
    if (active || (hot && !disabled)) rounded(dc,d.rcItem,active?highlight:panel,14);
    if (tab || id==LyricButton)
      label(dc,b,id==LyricButton?L"词":title,id==TrackTab||id==PlaylistTab||id==LyricButton?normalFont:smallFont,
            active?ink:id==LyricButton?tint:muted,DT_CENTER);
    else {
      auto symbol=id==Mode?static_cast<Control>(ModeLoop+static_cast<int>(playMode)):id;
      int variant=id==Speaker?static_cast<int>(SendMessageW(controls[Volume],TBM_GETPOS,0,0)):
        id==Play?(title==L"暂停"?1:title==L"取消"?2:0):id==Download && page==Page::Downloads && downloads.size();
      int size=id==Play ? 34 : id==Previous||id==Next?28:id==Mode||id==Speaker?23:20;
      icon(dc,symbol,b,active ? ink : tint,size,variant);
    }
  }
  if (d.itemState&ODS_FOCUS && !(SendMessageW(mainWindow,WM_QUERYUISTATE,0,0)&UISF_HIDEFOCUS)) {
    auto rect=d.rcItem; InflateRect(&rect,-2,-2);DrawFocusRect(dc,&rect);
  }
}

void position(Control id,Box b,HWND order=nullptr) {
  auto rect=bounds(b);
  SetWindowPos(controls[id],order,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,
      SWP_NOACTIVATE|SWP_SHOWWINDOW|(id<Flyout?SWP_NOZORDER:0));
}
ULONGLONG flyUntil{};
void hideFlyout() {
  if (fly==ControlCount) return;
  KillTimer(mainWindow,2);
  auto old=fly;
  fly=ControlCount;
  for (int i=Flyout;i<=Volume;++i) {
    if (GetFocus()==controls[i]) SetFocus(controls[old]);
    ShowWindow(controls[i],SW_HIDE);
  }
  hovered=ControlCount;
  InvalidateRect(controls[old],nullptr,FALSE);
}
void openFlyout(Control id) {
  if (fly!=id) {
    hideFlyout();
    fly=id;
    auto b=layout.flyout(id);
    if (prefs[P::Animation]) {
      auto box=bounds(b);
      SetWindowPos(controls[Flyout],HWND_TOP,box.left,box.top,box.right-box.left,box.bottom-box.top,SWP_NOACTIVATE);
      auto dir=prefs[P::RandomEffect] && GetTickCount64()%2 ? AW_HOR_NEGATIVE : AW_VER_NEGATIVE;
      AnimateWindow(controls[Flyout],75,AW_SLIDE|dir);
    }
    position(Flyout,b,HWND_TOP);
    if (id==Mode) {
      for (int i=ModeLoop;i<=ModeStop;++i)
        position(static_cast<Control>(i),{b.x+7+40*(i-ModeLoop),b.y+7,36,36},HWND_TOP);
    } else position(Volume,{b.x+12,b.y+9,b.w-24,32},HWND_TOP);
  }
  flyUntil=GetTickCount64()+330;
  SetTimer(mainWindow,2,60,nullptr);
}
void checkFlyout() {
  if (fly==ControlCount || GetCapture()==controls[Volume]) return;
  POINT pt{};GetCursorPos(&pt);ScreenToClient(mainWindow,&pt);
  Box region=layout.flyout(fly);
  region.h+=22;
  if (region.contains(dp(pt.x),dp(pt.y)) || layout.box[fly].contains(dp(pt.x),dp(pt.y)))
    flyUntil=GetTickCount64()+180;
  else if (GetTickCount64()>flyUntil) hideFlyout();
}
void tooltip(Control id,bool create=false) {
  auto control=controls[id];
  auto text=textOf(control);
  if (id==Status && current)
    text=std::wstring(details?L"收起歌词  ·  ":L"播放详情  ·  ")+titleOf(*current)+(current->artist.empty()?L"":L" - "+toWide(current->artist));
  if (id==Remove && page==Page::Downloads) text=L"移除记录（保留文件）";
  if (id==Speaker && controls[Volume]) text+=L"  "+std::to_wstring(SendMessageW(controls[Volume],TBM_GETPOS,0,0))+L"%";
  if (id==LyricButton) text=g_shell.lyricsVisible()?L"关闭桌面歌词":L"显示桌面歌词";
  if (!create && tipText[id]==text) return;
  tipText[id]=std::move(text);
  TOOLINFOW info{};
  info.cbSize=TTTOOLINFOW_V2_SIZE;
  info.hwnd=mainWindow;
  info.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
  info.uId=reinterpret_cast<UINT_PTR>(control);
  info.lpszText=tipText[id].data();
  SendMessageW(tips,create?TTM_ADDTOOLW:TTM_UPDATETIPTEXTW,0,reinterpret_cast<LPARAM>(&info));
}
LRESULT CALLBACK interactive(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
  auto id=static_cast<Control>(data);
  if (msg==WM_MOUSEMOVE && hovered!=id) {
    hovered=id;
    if (id!=Volume && id!=Seek && id!=Flyout) tooltip(id);
    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);
    if (id==Mode || id==Speaker) openFlyout(id);
    InvalidateRect(hwnd,nullptr,FALSE);
  }
  if (msg==WM_MOUSELEAVE) {
    if (hovered==id) hovered=ControlCount;
    InvalidateRect(hwnd,nullptr,FALSE);
  }
  if (msg==WM_SETCURSOR && id!=Flyout && (id!=Status || current || lastFailure)) {SetCursor(LoadCursorW(nullptr,IDC_HAND));return TRUE;}
  if (id==Speaker && msg==WM_KEYDOWN && (wp==VK_UP || wp==VK_DOWN)) {
    openFlyout(Speaker);
    SendMessageW(controls[Volume],WM_KEYDOWN,wp==VK_UP?VK_RIGHT:VK_LEFT,0);
    SendMessageW(controls[Volume],WM_KEYUP,wp==VK_UP?VK_RIGHT:VK_LEFT,0);
    return 0;
  }
  if (id==Speaker && msg==WM_MOUSEWHEEL) {
    auto value=SendMessageW(controls[Volume],TBM_GETPOS,0,0);
    SendMessageW(controls[Volume],TBM_SETPOS,TRUE,value+(GET_WHEEL_DELTA_WPARAM(wp)>0 ? 5 : -5));
    SendMessageW(mainWindow,WM_HSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(controls[Volume]));
    openFlyout(Speaker);
    return 0;
  }
  if (id==Seek || id==Volume) {
    if (id==Seek && !current && (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK)) return 0;
    RECT r{};GetClientRect(hwnd,&r);
    int pad=id==Volume ? px(8):0,span=std::max(1,int(r.right)-2*pad);
    int max=id==Seek ? 1000:100;
    if (msg==WM_PAINT) {
      PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);
      fill(dc,r,background);
      int at=pad+MulDiv(static_cast<int>(SendMessageW(hwnd,TBM_GETPOS,0,0)),span,max);
      int cy=r.bottom/2,thick=px(id==Volume || hovered==id ? 2:1);
      fill(dc,{pad,cy-thick,r.right-pad,cy+thick},lineColor);
      fill(dc,{pad,cy-thick,at,cy+thick},accent);
      if (id==Volume || hovered==id || GetCapture()==hwnd) {
        int size=px(id==Volume?6:5);
        rounded(dc,{at-size,cy-size,at+size,cy+size},accent,id==Volume?12:10);
      }
      EndPaint(hwnd,&ps);
      return 0;
    }
    if (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK || (GetCapture()==hwnd && (msg==WM_MOUSEMOVE || msg==WM_LBUTTONUP))) {
      if (msg!=WM_MOUSEMOVE && msg!=WM_LBUTTONUP) {SetFocus(hwnd);SetCapture(hwnd);}
      auto pos=std::clamp(MulDiv(GET_X_LPARAM(lp)-pad,max,span),0,max);
      SendMessageW(hwnd,TBM_SETPOS,TRUE,pos);
      if (msg==WM_LBUTTONUP) ReleaseCapture();
      if (id==Volume || msg==WM_LBUTTONUP)
        SendMessageW(mainWindow,WM_HSCROLL,msg==WM_LBUTTONUP?TB_ENDTRACK:TB_THUMBTRACK,reinterpret_cast<LPARAM>(hwnd));
      return 0;
    }
  }
  return DefSubclassProc(hwnd,msg,wp,lp);
}
int songAt(HWND hwnd,LPARAM lp) {
  if (visible.empty()) return -1;
  auto hit=SendMessageW(hwnd,LB_ITEMFROMPOINT,0,lp);
  RECT row{};POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
  if (HIWORD(hit) || SendMessageW(hwnd,LB_GETITEMRECT,LOWORD(hit),reinterpret_cast<LPARAM>(&row))==LB_ERR || !PtInRect(&row,p)) return -1;
  return LOWORD(hit);
}

LRESULT CALLBACK searchPrompt(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
  if (msg==WM_PAINT && GetFocus()!=hwnd && !GetWindowTextLengthW(hwnd)) {
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(hwnd,&ps);
    RECT r{};
    GetClientRect(hwnd,&r);
    fill(dc,r,panel);
    label(dc,{0,0,dp(r.right),dp(r.bottom)},browsingLists() ? L"搜索公开歌单" : onlineView ? L"搜索歌曲或歌手" :
          dp(r.right)>190 ? L"搜索歌名、歌手或专辑" : L"搜索歌单",normalFont,muted);
    EndPaint(hwnd,&ps);
    return 0;
  }
  if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS) InvalidateRect(hwnd,nullptr,TRUE);
  return DefSubclassProc(hwnd,msg,wp,lp);
}
LRESULT CALLBACK emptyList(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg==WM_MOUSEMOVE || msg==WM_MOUSELEAVE) {
    int at=msg==WM_MOUSELEAVE?-1:songAt(hwnd,lp);
    if (at!=hoverRow) {
      TRACKMOUSEEVENT tr{sizeof(tr),TME_LEAVE,hwnd,0};TrackMouseEvent(&tr);
      for (auto i:{hoverRow,at}) {
        RECT r{};
        if (i>=0 && SendMessageW(hwnd,LB_GETITEMRECT,i,reinterpret_cast<LPARAM>(&r))!=LB_ERR) InvalidateRect(hwnd,&r,FALSE);
      }
      hoverRow=at;
    }
  }
  if (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) {
    RECT r{};GetClientRect(hwnd,&r);
    int fromRight=dp(r.right)-dp(GET_X_LPARAM(lp));
    int at=songAt(hwnd,lp);
    if (at>=0 && fromRight<=78) {
      if (msg==WM_LBUTTONDOWN) {
        SendMessageW(hwnd,LB_SETCURSEL,at,0);
        if (fromRight<=39 && !browsingLists()) {
          SendMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(baseId+Songs,LBN_SELCHANGE),reinterpret_cast<LPARAM>(hwnd));
          SendMessageW(controls[Collect],BM_CLICK,0,0);
        } else SendMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(baseId+Songs,LBN_DBLCLK),reinterpret_cast<LPARAM>(hwnd));
      }
      return 0;
    }
  }
  if (msg==WM_PAINT && (visible.empty() || settings.wallpaper.image)) {
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(hwnd,&ps);
    RECT r{}; GetClientRect(hwnd,&r);
    fill(dc,r,background);
    settings.wallpaper.paint(dc,prefs,hwnd);
    int w=dp(r.right),y=dp(r.bottom)/2;
    if (!visible.empty()) {
      // Paint the fixed backdrop once, including the space below a short list.
      int selected=int(SendMessageW(hwnd,LB_GETCURSEL,0,0));
      for (int i=int(SendMessageW(hwnd,LB_GETTOPINDEX,0,0));i>=0 && i<int(visible.size());++i) {
        RECT row{};
        if (SendMessageW(hwnd,LB_GETITEMRECT,i,reinterpret_cast<LPARAM>(&row))==LB_ERR || row.top>=r.bottom) break;
        if (!RectVisible(dc,&row) || visible[i]>=displayed().size()) continue;
        if (i==selected || i==hoverRow) fill(dc,row,i==selected ? highlight : panel);
        columns(dc,0,dp(row.top),w,dp(row.bottom-row.top),&displayed()[visible[i]],i+1);
      }
    } else if (page==Page::Downloads) {
      label(dc,{0,y-27,w,26},downloaded.empty()?L"还没有下载记录":L"没有匹配的下载",boldFont,primary,DT_CENTER);
      label(dc,{0,y+4,w,26},L"下载完成的歌曲会显示在这里",smallFont,muted,DT_CENTER);
    } else if (onlineView) {
      label(dc,{0,y-27,w,26},searchMessage.empty() ? browsingLists() ? L"搜索在线歌单":L"搜索在线音乐" : searchMessage,boldFont,primary,DT_CENTER);
      label(dc,{0,y+4,w,26},browse==Browse::Detail?L"可以返回歌单搜索结果":browsingLists()?L"输入歌单名称后按回车，双击打开歌单":platform==Combined ? L"综合搜索网易云、酷狗和酷我。输入歌名或歌手后按回车。" :
            L"输入歌名或歌手后按回车。播放前请先设置音源。",smallFont,muted,DT_CENTER);
    } else {
      label(dc,{0,y-27,w,26},songs.empty() ? L"歌单里还没有歌曲" : L"没有找到匹配的歌曲",boldFont,primary,DT_CENTER);
      label(dc,{0,y+4,w,26},songs.empty() ? L"添加本地歌曲或文件夹，也可以从左侧导入歌单" :
            L"试试其他歌名、歌手或专辑",smallFont,muted,DT_CENTER);
    }
    EndPaint(hwnd,&ps);
    return 0;
  }
  // A native list box scrolls existing pixels, which would also move the wallpaper.
  if (settings.wallpaper.image && (msg==WM_VSCROLL || msg==WM_MOUSEWHEEL || msg==WM_KEYDOWN ||
      msg==LB_SETTOPINDEX || msg==LB_SETCURSEL || msg==WM_TIMER || msg==WM_CHAR)) {
    auto top=SendMessageW(hwnd,LB_GETTOPINDEX,0,0);
    auto result=DefSubclassProc(hwnd,msg,wp,lp);
    if (top!=SendMessageW(hwnd,LB_GETTOPINDEX,0,0)) InvalidateRect(hwnd,nullptr,FALSE);
    return result;
  }
  return DefSubclassProc(hwnd,msg,wp,lp);
}

void resize() {
  if (!controls[Volume]) return;
  RECT r{};
  GetClientRect(mainWindow,&r);
  hideFlyout();
  layout=Layout(dp(r.right),dp(r.bottom),page,browse);
  settings.wallpaper.area=bounds({Layout::rail,0,layout.right+20-Layout::rail,layout.footer-5});
  for (int i=0;i<ControlCount;++i) {
    auto b=layout.box[i];
    if (!b.w || (details && i>SettingsTab && i<Previous)) {ShowWindow(controls[i],SW_HIDE); continue;}
    if (i==Search) { int indent=onlineView?12:36; b.x+=indent; b.w-=indent+8; b.y+=8; b.h-=12; }
    position(static_cast<Control>(i),b);
    InvalidateRect(controls[i],nullptr,FALSE);
  }
  if (settings.window) {
    if (page==Page::Settings && !details)
      SetWindowPos(settings.window,HWND_TOP,px(Layout::rail),px(66),r.right-px(Layout::rail),px(layout.footer-72),
                   SWP_NOACTIVATE|SWP_SHOWWINDOW);
    else ShowWindow(settings.window,SW_HIDE);
  }
  InvalidateRect(mainWindow,nullptr,FALSE);
}
void changeFonts() {
  auto set=[](HFONT& font,int size,int weight) {
    if (font) DeleteObject(font);
    static constexpr int adjust[]{-3,-1,0,2,4,6};
    font=CreateFontW(-px(size+adjust[prefs[P::FontSize]]),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,prefs.font.empty()?L"Microsoft YaHei UI":prefs.font.c_str());
  };
  if (compactFont) DeleteObject(compactFont);
  compactFont=CreateFontW(-px(13),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
      OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
  set(normalFont,14,FW_NORMAL);
  set(smallFont,13,FW_NORMAL);
  set(boldFont,18,FW_SEMIBOLD);
  set(titleFont,24,FW_BOLD);
  settings.dpi=dpi;
  settings.font=normalFont;
  settings.heading=boldFont;
  settings.small=smallFont;
  settings.refresh();
  for (auto h:controls) SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),TRUE);
  SendMessageW(controls[Lists],LB_SETITEMHEIGHT,0,px(40));
  SendMessageW(controls[Songs],LB_SETITEMHEIGHT,0,px(43));
}
void createControls() {
  tips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
    CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,mainWindow,nullptr,GetModuleHandleW(nullptr),nullptr);
  SendMessageW(tips,TTM_SETMAXTIPWIDTH,0,px(370));
  SendMessageW(tips,TTM_SETDELAYTIME,TTDT_INITIAL,270);
  SendMessageW(tips,TTM_SETDELAYTIME,TTDT_RESHOW,80);
  auto make=[](Control id, const wchar_t* cls, const wchar_t* text, DWORD style) {
    controls[id]=CreateWindowExW(0,cls,text,WS_CHILD|WS_CLIPSIBLINGS|style,0,0,0,0,mainWindow,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(baseId+id)),GetModuleHandleW(nullptr),nullptr);
    if (!controls[id]) throw std::runtime_error("无法创建播放器控件");
  };
  auto button=[&](Control id,const wchar_t* text) {
    make(id,L"BUTTON",text,BS_OWNERDRAW|(id==Flyout?0:WS_TABSTOP));
    SetWindowSubclass(controls[id],interactive,1,id);
    if (id==Flyout) return;
    tooltip(id,true);
  };
  constexpr DWORD listStyle=WS_TABSTOP|WS_VSCROLL|LBS_NODATA|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY;
  SendMessageW(mainWindow,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(lightIcon(GetSystemMetrics(SM_CXSMICON))));
  auto savedImage=library->option(Wallpaper::key);
  settings.wallpaper.restore(savedImage);
  if (!savedImage.empty() && !settings.wallpaper.image)
    settings.wallpaperError=L"无法读取已保存的背景，请重新导入或恢复默认";
  settings.create(mainWindow,prefs);
  netCover=prefs[P::NetCover];
  netLyrics=prefs[P::NetLyrics];
  button(Discover,L"在线搜索与在线歌单");
  button(LibraryTab,L"我的列表");
  button(DownloadsTab,L"我的下载");
  button(SettingsTab,L"设置");
  button(TrackTab,L"单曲");
  button(PlaylistTab,L"在线歌单");
  button(Back,L"返回歌单搜索结果");
  button(OpenDir,L"打开文件所在文件夹");
  button(More,L"更多操作 · 重命名、去重与移除");
  button(Speaker,L"音量");
  button(LyricButton,L"桌面歌词");
  button(Flyout,L"");
  for (int i=ModeLoop;i<=ModeStop;++i) button(static_cast<Control>(i),modeNames[i-ModeLoop]);
  button(Sources,L"音源设置");
  showSource();
  for (int i=Combined;i<=MG;++i) button(static_cast<Control>(i),platformNames[i-Combined]);
  button(Submit,L"搜索");
  button(Collect,L"加入歌单");
  button(Download,L"下载");
  button(PrevPage,L"上一页");
  button(NextPage,L"下一页");
  make(Lists,L"LISTBOX",L"我的歌单",listStyle);
  button(Create,L"新建歌单");
  button(Import,L"导入歌单");
  button(SortList,L"排序");
  button(Duplicates,L"去重");
  button(ExportList,L"导出歌单");
  button(Rename,L"重命名");
  button(DeleteList,L"删除");
  make(Search,L"EDIT",L"",WS_TABSTOP|ES_AUTOHSCROLL);
  SetWindowSubclass(controls[Search],searchPrompt,1,0);
  button(Add,L"添加歌曲");
  button(Control::Folder,L"文件夹");
  button(Up,L"上移");
  button(Down,L"下移");
  button(Remove,L"移除");
  make(Songs,L"LISTBOX",L"歌曲",listStyle);
  SetWindowSubclass(controls[Songs],emptyList,1,0);
  button(Previous,L"上一首");
  button(Play,L"播放");
  button(Next,L"下一首");
  button(Status,L"双击歌曲开始播放");
  make(Seek,TRACKBAR_CLASSW,L"进度",WS_TABSTOP|TBS_NOTICKS);
  button(Mode,L"播放模式");
  playMode=library->playMode();
  showMode();
  make(Volume,TRACKBAR_CLASSW,L"音量",WS_TABSTOP|TBS_NOTICKS);
  SendMessageW(controls[Seek],TBM_SETRANGE,TRUE,MAKELONG(0,1000));
  SendMessageW(controls[Volume],TBM_SETRANGE,TRUE,MAKELONG(0,100));
  auto saved=library->option("player.volume");
  SendMessageW(controls[Volume],TBM_SETPOS,TRUE,saved.empty()?100:std::clamp(std::atoi(saved.c_str()),0,100));
  SetWindowSubclass(controls[Seek],interactive,1,Seek);
  SetWindowSubclass(controls[Volume],interactive,1,Volume);
  changeFonts();
  resize();
  reloadLists();
}

void requestExit() { PostMessageW(mainWindow,WM_APP+22,0,0); }
void toggleFull() {
  if (!fullscreen) {
    GetWindowPlacement(mainWindow,&oldPlacement);
    MONITORINFO m{sizeof(m)};
    GetMonitorInfoW(MonitorFromWindow(mainWindow,MONITOR_DEFAULTTONEAREST),&m);
    auto r=m.rcMonitor;
    SetWindowLongPtrW(mainWindow,GWL_STYLE,GetWindowLongPtrW(mainWindow,GWL_STYLE)&~WS_OVERLAPPEDWINDOW);
    SetWindowPos(mainWindow,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
  } else {
    SetWindowLongPtrW(mainWindow,GWL_STYLE,GetWindowLongPtrW(mainWindow,GWL_STYLE)|WS_OVERLAPPEDWINDOW);
    SetWindowPlacement(mainWindow,&oldPlacement);
    SetWindowPos(mainWindow,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
  }
  fullscreen=!fullscreen;
}
constexpr int widths[]{810,960,1120,1240,1370,1520,1700};
void applySize() {
  if (fullscreen) toggleFull();
  if (IsZoomed(mainWindow)) ShowWindow(mainWindow,SW_RESTORE);
  MONITORINFO m{sizeof(m)};
  GetMonitorInfoW(MonitorFromWindow(mainWindow,MONITOR_DEFAULTTONEAREST),&m);
  auto a=m.rcWork;
  int width=px(widths[prefs[P::Size]]);
  int h=std::min<int>(width*9/14,a.bottom-a.top);
  int w=std::min<int>(width,a.right-a.left);
  SetWindowPos(mainWindow,nullptr,(a.left+a.right-w)/2,(a.top+a.bottom-h)/2,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
}
void applyKeys(bool enable) {
  static constexpr int media[]{VK_MEDIA_PLAY_PAUSE,VK_MEDIA_PREV_TRACK,VK_MEDIA_NEXT_TRACK};
  for (int i=0;i<3;++i) {
    UnregisterHotKey(mainWindow,1+i);
    if (enable && prefs[P::GlobalKeys]) RegisterHotKey(mainWindow,1+i,MOD_NOREPEAT,media[i]);
  }
  for (int i=0;i<int(Action::Count);++i) UnregisterHotKey(mainWindow,10+i);
  for (int i=0;i<int(Action::Count);++i) {
    int key=prefs.keys[i+int(Action::Count)];
    settings.conflicts[i]=enable && prefs[P::GlobalKeys] && key &&
       !RegisterHotKey(mainWindow,10+i,(key>>8)|MOD_NOREPEAT,key&255);
  }
  settings.refresh();
}
void repaintWallpaper() {
  RedrawWindow(mainWindow,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}
void importWallpaper(const fs::path& path) {
  if (settings.importing) return;
  jobs.start(Task::Wallpaper,[path](std::stop_token) {
    auto result=Wallpaper::prepare(path);
    return [result=std::move(result)]() mutable {
      // Commit before replacing the visible image so a failed write keeps the previous one.
      library->setOption(Wallpaper::key,result.encoded);
      settings.wallpaper.image=std::move(result.image);
      settings.importing=false;
      repaintWallpaper();
    };
  },[](const std::string& error){
    settings.importing=false;
    settings.wallpaperError=toWide(error);
    settings.refresh();
  });
  settings.wallpaperError.clear();
  settings.importing=true;
  settings.refresh();
}
void changeSetting(P id,int value) {
  if (id==P::Wallpaper) {
    if (value==1) {
      if (settings.importing) {
        jobs.cancel(Task::Wallpaper);
        settings.importing=false;
      } else {
        library->setOption(Wallpaper::key,"");
        settings.wallpaper.image.reset();
      }
      settings.wallpaperError.clear();
      repaintWallpaper();
    } else if (!settings.importing) {
      auto files=chooseFiles(mainWindow,Pick::Wallpaper);
      if (!files.empty()) importWallpaper(files.front());
    }
    return;
  }
  auto previous=prefs;
  auto& e=preferences[int(id)];
  if (e.parent!=P::Count && !prefs[e.parent]) return;
  if (id==P::Timer || id==P::Font) {
    auto menu=CreatePopupMenu();
    if (id==P::Timer) {
      for (auto minutes:{5,10,15,20,30,45,60,90,120})
        AppendMenuW(menu,MF_STRING,minutes,(std::to_wstring(minutes)+L" 分钟后暂停").c_str());
      if (settings.deadline) AppendMenuW(menu,MF_STRING,999,L"取消定时暂停");
    } else {
      AppendMenuW(menu,MF_STRING,1,L"默认字体");
      AppendMenuW(menu,MF_STRING,2,L"选择系统字体…");
    }
    POINT pt{};GetCursorPos(&pt);
    int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWindow,nullptr);
    DestroyMenu(menu);
    if (!choice) return;
    if (id==P::Timer) {
      settings.deadline=choice==999 ? 0 : GetTickCount64()+choice*60000;
      return;
    }
    if (choice==1) prefs.font.clear();
    else {
      LOGFONTW f{};
      GetObjectW(normalFont,sizeof(f),&f);
      CHOOSEFONTW choose{sizeof(choose)};
      choose.hwndOwner=mainWindow;
      choose.lpLogFont=&f;
      choose.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_NOSIZESEL|CF_NOSTYLESEL|CF_FORCEFONTEXIST;
      if (!ChooseFontW(&choose)) return;
      prefs.font=f.lfFaceName;
    }
  } else if (lyricColor(id)) {
    if (value<0) {
      static COLORREF custom[16]{};
      CHOOSECOLORW dialog{sizeof(dialog)};
      dialog.hwndOwner=mainWindow;
      dialog.rgbResult=prefs[id];
      dialog.lpCustColors=custom;
      dialog.Flags=CC_FULLOPEN|CC_RGBINIT;
      if (!ChooseColorW(&dialog)) return;
      value=int(dialog.rgbResult);
    }
    prefs[id]=value&0xffffff;
  } else if (lyricScale(id)) {
    prefs[id]=std::clamp(value,lyricMin(id),lyricMax(id));
  } else if (id==P::LogDirectory && value==1) {
    prefs.logDir.clear();
  } else if (id==P::Directory || id==P::LogDirectory) {
    auto folders=chooseFiles(mainWindow,id==P::Directory ? Pick::Destination : Pick::LogDirectory);
    if (folders.empty()) return;
    (id==P::Directory ? prefs.dir : prefs.logDir)=folders.front().wstring();
  } else {
    if (value<0 || value>=(e.choices.empty()?2:int(e.choices.size()))) return;
    prefs[id]=value;
  }
  try { prefs.save(*library,id); }
  catch (...) { prefs=std::move(previous); throw; }
  if (id==P::LogDirectory || id==P::LogHistory || id==P::LogDuration) {
    samplePlayback();
    configurePlaybackLog();
  }
  if (id==P::Font || id==P::FontSize) {changeFonts();resize();}
  if (id==P::Size) applySize();
  if (id==P::WallpaperOpacity) repaintWallpaper();
  if (id==P::GlobalKeys) applyKeys(true);
  if (id==P::Resume || id==P::AutoPlay) {
    if (!prefs[P::Resume] && !prefs[P::AutoPlay]) {
      library->setOption("player.last","");
      library->setOption("player.lastOnline","");
      pendingSeek=0;
    } else remember();
  }
  if (id==P::Downloads && !value) downloads.cancel();
  if (id==P::PauseDevice) deviceId=value ? lx::audio::defaultDeviceId() : L"";
  if (id==P::NetCover) {
    netCover=value;
    if (!jobs.busy(Task::Playback)) refreshCover();
  }
  if (id==P::NetLyrics || id==P::Karaoke || id==P::Traditional) {
    netLyrics=prefs[P::NetLyrics];
    if (!jobs.busy(Task::Playback)) refreshLyrics();
  }
  if (id==P::Desktop) InvalidateRect(controls[LyricButton],nullptr,FALSE);
  if (id==P::Progress && !value) g_shell.setTaskbarProgress(0,0,false);
  if (id==P::Font || (id>=P::Desktop && id<=P::BoldExtra) || id==P::Progress) g_shell.apply(prefs);
  settings.refresh();
  updateActions();
}
void favorite() {
  if (!current) return;
  auto song=*current;
  auto it=std::find_if(lists.begin(),lists.end(),[](auto& l){return l.name=="我喜欢";});
  std::string id;
  if (it==lists.end()) {
    id=library->create("我喜欢");
    library->select(activeList);
    reloadLists();
  } else id=it->id;
  if (playingList!="@search") library->copyTrack(song.id,id);
  else if (!song.filePath.empty()) library->addFiles(id,{fs::path(toWide(song.filePath))});
  else library->saveOnline(id,metadata(song));
  library->setOption("dislike."+song.source+"."+(song.filePath.empty()?song.songId:song.filePath),"0");
  if (activeList==id) reloadTracks(song.id);
  status(L"已收藏到「我喜欢」");
}
void runAction(Action action) {
  static int beforeMute=60;
  switch (action) {
    case Action::Toggle: playOrPause();break;
    case Action::Prev: command(Previous,BN_CLICKED);break;
    case Action::Next: command(Next,BN_CLICKED);break;
    case Action::Forward: case Action::Rewind: seekTo(elapsedSeconds+(action==Action::Forward?5:-5));break;
    case Action::Focus:
      if (details) showDetails(false);
      if (page==Page::Settings || !layout.box[Search].w) showPage(Page::Library);
      ShowWindow(mainWindow,SW_RESTORE);SetForegroundWindow(mainWindow);
      SetFocus(controls[Search]);SendMessageW(controls[Search],EM_SETSEL,0,-1);break;
    case Action::Minimize:
      ShowWindow(mainWindow,IsIconic(mainWindow)||!IsWindowVisible(mainWindow)?SW_RESTORE:SW_MINIMIZE);break;
    case Action::Show:
      if (IsWindowVisible(mainWindow) && !IsIconic(mainWindow))
        ShowWindow(mainWindow,g_shell.canHide()?SW_HIDE:SW_MINIMIZE);
      else {ShowWindow(mainWindow,SW_RESTORE);SetForegroundWindow(mainWindow);}
      break;
    case Action::Exit: requestExit();break;
    case Action::Mute: case Action::Louder: case Action::Quieter: {
      int v=int(SendMessageW(controls[Volume],TBM_GETPOS,0,0));
      if (action==Action::Mute) {
        if (v) {beforeMute=v;v=0;} else v=beforeMute;
      } else v+=action==Action::Louder?5:-5;
      SendMessageW(controls[Volume],TBM_SETPOS,TRUE,std::clamp(v,0,100));
      SendMessageW(mainWindow,WM_HSCROLL,TB_ENDTRACK,reinterpret_cast<LPARAM>(controls[Volume]));
      break;
    }
    case Action::Favorite: favorite();break;
    case Action::Dislike:
      if (current) {
        library->setOption("dislike."+current->source+"."+(current->filePath.empty()?current->songId:current->filePath),"1");
        step(Advance::Finished);
      }
      break;
    default: break;
  }
}
bool keyDown(const MSG& msg) {
  int vk=int(msg.wParam);
  if (vk==VK_SHIFT || vk==VK_CONTROL || vk==VK_MENU || vk==VK_LWIN || vk==VK_RWIN) return false;
  int mods=(GetKeyState(VK_SHIFT)<0 ? MOD_SHIFT:0)|(GetKeyState(VK_CONTROL)<0 ? MOD_CONTROL:0)|
    (GetKeyState(VK_MENU)<0 ? MOD_ALT:0)|((GetKeyState(VK_LWIN)<0 || GetKeyState(VK_RWIN)<0)?MOD_WIN:0);
  int key=chord(vk,mods);
  if (settings.capture>=0) {
    int index=settings.capture;
    settings.capture=-1;
    if (vk!=VK_ESCAPE) {
      if (vk==VK_DELETE || vk==VK_BACK) key=0;
      if (key && index>=int(Action::Count) && !mods && (vk<VK_F1 || vk>VK_F24)) {
        status(L"全局快捷键请使用组合键或功能键");
      } else if (key && prefs.keys[index]!=key && std::find(prefs.keys.begin(),prefs.keys.end(),key)!=prefs.keys.end()) {
        status(L"此快捷键已分配，请先清除原绑定");
      } else {
        library->setOption(keyName(index),std::to_string(key));
        prefs.keys[index]=key;
      }
    }
    applyKeys(true);
    return true;
  }
  if (vk==VK_ESCAPE && fly!=ControlCount) {hideFlyout();return true;}
  if (vk==VK_ESCAPE && details) {showDetails(false);return true;}
  if ((!mods && vk==VK_F11) || (vk==VK_ESCAPE && fullscreen)) {toggleFull();return true;}
  if (!prefs[P::LocalKeys] || (msg.hwnd==controls[Search] && !(mods&MOD_ALT) && (vk<VK_F1 || vk>VK_F24))) return false;
  for (int i=0;i<int(Action::Count);++i) if (key==prefs.keys[i]) {
    SendMessageW(mainWindow,WM_APP+23,i,0);
    return true;
  }
  return false;
}
void restorePlayback() {
  auto saved=library->option("player.last");
  auto a=saved.find('|'),b=saved.rfind('|');
  if (a!=saved.npos && b>a && (prefs[P::AutoPlay] || prefs[P::Resume])) {
    auto list=saved.substr(0,a),id=saved.substr(a+1,b-a-1);
    auto queue=list=="@downloads" ? library->downloads() : list=="@search" ?
        library->lastOnline() : library->tracks(list);
    auto it=std::find_if(queue.begin(),queue.end(),[&](auto& t){return t.id==id;});
    if (it!=queue.end()) {
      if (list=="@downloads" || list=="@search") {searchQueue=queue;list="@search";}
      auto seconds=prefs[P::Resume]?std::max(0,std::atoi(saved.c_str()+b+1)):0;
      if (prefs[P::AutoPlay]) playTrack(*it,list,seconds);
      else {
        current=*it;playingList=list;pendingSeek=seconds;
        status(L"点击播放，从 "+timeText(seconds)+L" 继续");
        if (list==activeList) filter(id);
      }
      return;
    }
  }
  if (prefs[P::AutoPlay] && !songs.empty()) playDisplayed(songs.front());
}
LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) try {
  switch (msg) {
    case WM_APP+21: toggleDesktop();return 0;
    case WM_APP+22:
      try {remember();} catch (const std::exception& e) {MessageBoxW(hwnd,toWide(e.what()).c_str(),L"保存播放进度失败",MB_ICONWARNING);}
      DestroyWindow(hwnd);
      return 0;
    case WM_APP+23: runAction(Action(wp));return 0;
    case WM_CLOSE:
      if (prefs[P::ToTray] && g_shell.canHide()) ShowWindow(hwnd,SW_HIDE);
      else requestExit();
      return 0;
    case changePreference: if (wp<int(P::Count)) changeSetting(P(wp),int(lp));return 0;
    case captureKey:
      if (wp<prefs.keys.size()) {settings.capture=int(wp);applyKeys(false);}
      return 0;
    case WM_LBUTTONDOWN: {
      int x=dp(GET_X_LPARAM(lp)),y=dp(GET_Y_LPARAM(lp));
      if (details && current && detailClick(x,y,false)) return 0;
      if (current && layout.art.contains(x,y)) {
        showDetails(!details);return 0;
      }
      if (details && detail.frozen<0 && prefs[P::Drag] && !g_lyrics.empty() && DetailLayout(layout).lyrics.contains(x,y)) {
        dragStart=y;dragLine=dragOrigin=std::max(0,detailLine);SetCapture(hwnd);
      }
      break;
    }
    case WM_MOUSEMOVE:
      if (dragLine>=0 && !g_lyrics.empty() && GetCapture()==hwnd) {
        int delta=dragStart-dp(GET_Y_LPARAM(lp));
        dragLine=std::clamp(dragOrigin+int(std::round(double(delta)/lyricGap)),0,int(g_lyrics.size())-1);
        InvalidateRect(hwnd,nullptr,FALSE);
      }
      break;
    case WM_LBUTTONUP:
      if (dragLine>=0 && GetCapture()==hwnd) {
        if (valid(dragLine,g_lyrics.size()) && dragLine!=dragOrigin) seekTo(g_lyrics[dragLine].first);
        ReleaseCapture();
      }
      break;
    case WM_CAPTURECHANGED: dragLine=-1;InvalidateRect(hwnd,nullptr,FALSE);break;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_ACTIVATE:
      if (LOWORD(wp)==WA_INACTIVE) {
        hideFlyout();
        if (settings.capture>=0) {settings.capture=-1;applyKeys(true);}
      }
      break;
    case WM_GETMINMAXINFO: {
      RECT r{0,0,px(Layout::minWidth),px(Layout::minHeight)};
      AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,dpi);
      reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={r.right-r.left,r.bottom-r.top};
      return 0;
    }
    case WM_DPICHANGED: {
      dpi=HIWORD(wp);
      auto* rect=reinterpret_cast<RECT*>(lp);
      if (controls[Volume]) changeFonts();
      SetWindowPos(hwnd,nullptr,rect->left,rect->top,rect->right-rect->left,rect->bottom-rect->top,
                   SWP_NOZORDER|SWP_NOACTIVATE);
      resize();
      return 0;
    }
    case WM_SIZE: if (wp!=SIZE_MINIMIZED) resize(); return 0;
    case WM_PAINT: paint(hwnd); return 0;
    case WM_MEASUREITEM: {
      auto* item=reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
      item->itemHeight=px(item->CtlID==baseId+Lists ? 40 : 43);
      return TRUE;
    }
    case WM_DRAWITEM: drawItem(*reinterpret_cast<DRAWITEMSTRUCT*>(lp)); return TRUE;
    case WM_CTLCOLORLISTBOX:
      return reinterpret_cast<LRESULT>(reinterpret_cast<HWND>(lp)==controls[Lists] ? sideBrush : darkBrush);
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
      auto dc=reinterpret_cast<HDC>(wp);
      SetTextColor(dc,primary);
      SetBkColor(dc,msg==WM_CTLCOLOREDIT ? panel : footer);
      return reinterpret_cast<LRESULT>(msg==WM_CTLCOLOREDIT ? panelBrush : footerBrush);
    }
    case WM_COMMAND: {
      int id=LOWORD(wp)-baseId;
      if (lp && id>=0 && id<ControlCount && controls[Volume]) command(static_cast<Control>(id),HIWORD(wp));
      else if (!lp && HIWORD(wp)==THBN_CLICKED && LOWORD(wp)>=1001 && LOWORD(wp)<=1003)
        command(LOWORD(wp)==1001 ? Play : LOWORD(wp)==1002 ? Previous : Next,BN_CLICKED);
      return 0;
    }
    case WM_HOTKEY:
      if (wp>=1 && wp<=3) runAction(Action(wp-1));
      if (wp>=10 && wp<10+int(Action::Count)) runAction(Action(wp-10));
      return 0;
    case WM_SETCURSOR:
      if (details && LOWORD(lp)==HTCLIENT && reinterpret_cast<HWND>(wp)==hwnd) {
        POINT pt{};GetCursorPos(&pt);ScreenToClient(hwnd,&pt);
        DetailLayout frame(layout);
        auto hit=[&](Box b){return b.contains(dp(pt.x),dp(pt.y));};
        if (hit(frame.close) || std::any_of(frame.actions.begin(),frame.actions.end(),hit)) {
          SetCursor(LoadCursorW(nullptr,IDC_HAND)); return TRUE;
        }
      }
      break;
    case WM_MOUSEWHEEL:
      if (details && detail.frozen>=0) {
        detail.scroll(-GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA,g_lyrics);
        InvalidateRect(hwnd,nullptr,FALSE);
        return 0;
      }
      break;
    case WM_CONTEXTMENU:
      if (details && current && reinterpret_cast<HWND>(wp)==hwnd) {
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&pt);
        if (detailClick(dp(pt.x),dp(pt.y),true)) return 0;
      }
      if (reinterpret_cast<HWND>(wp)==controls[Songs]) { songMenu(lp); return 0; }
      break;
    case WM_HSCROLL:
      if (reinterpret_cast<HWND>(lp)==controls[Volume]) {
        if (stream.active()) stream.setVolume(volume());
        else player.setVolume(volume());
        InvalidateRect(controls[Speaker],nullptr,FALSE);
        if (LOWORD(wp)!=TB_THUMBTRACK) library->setOption("player.volume",std::to_string(SendMessageW(controls[Volume],TBM_GETPOS,0,0)));
      }
      if (reinterpret_cast<HWND>(lp)==controls[Seek] && current && !jobs.busy(Task::Playback) && !stream.opening()) {
        auto fraction=SendMessageW(controls[Seek],TBM_GETPOS,0,0)/1000.0;
        if (stream.active()) stream.seekFraction(fraction);
        else player.seekFraction(fraction);
      }
      return 0;
    case WM_TIMER: {
      // A modal dialog can dispatch another timer before this handler returns.
      static bool updating=false;
      if (updating) return 0;
      updating=true;
      struct Guard { ~Guard(){ updating=false; } } guard;
      try {
        if (wp==1) tick();
        else if (wp==2) checkFlyout();
      } catch (const std::exception& e) {
        status(L"更新失败  "+toWide(e.what()));
      }
      return 0;
    }
    case WM_APP+20: tray(hwnd,lp); return 0;
  }
  return DefWindowProcW(hwnd,msg,wp,lp);
} catch (const std::exception& error) {
  MessageBoxW(hwnd,toWide(error.what()).c_str(),L"LX Music Light",MB_ICONWARNING);
  return 0;
}

fs::path defaultLibrary() {
  PWSTR path=nullptr;
  if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))
    throw std::runtime_error("无法定位本地应用数据目录");
  fs::path dir(path);
  CoTaskMemFree(path);
  return dir/L"LX Music Native"/L"playlists.db";
}
int run(HINSTANCE instance,int show) {
  fs::path audio,preview,database;
  int argc=0;
  auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
  if (args && argc>=3) {
    std::wstring flag=args[1];
    if (flag==L"--test-db") preview=args[2];
    else if (flag==L"--library") database=args[2];
    else if (flag==L"--test-audio") audio=args[2];
  }
  if (args) LocalFree(args);
  if (!preview.empty()) {
    library=std::make_unique<lx::storage::PlaylistStore>(":memory:",false);
    library->importFile(preview);
  } else {
    if (!audio.empty()) database=L":memory:";
    library=std::make_unique<lx::storage::PlaylistStore>(database.empty()?defaultLibrary():database);
  }
  INITCOMMONCONTROLSEX common{sizeof(common),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES|ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&common);
  dpi=GetDpiForSystem();
  darkBrush=CreateSolidBrush(background);
  sideBrush=CreateSolidBrush(sidebar);
  footerBrush=CreateSolidBrush(footer);
  panelBrush=CreateSolidBrush(panel);
  WNDCLASSW wc{};
  wc.hInstance=instance;
  wc.lpfnWndProc=windowProc;
  wc.hIcon=lightIcon(GetSystemMetrics(SM_CXICON));
  wc.lpszClassName=L"LXMusicNativeWindow";
  wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  wc.hbrBackground=darkBrush;
  RegisterClassW(&wc);
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  prefs.load(*library);
  configurePlaybackLog();
  int width=std::min<int>(px(widths[prefs[P::Size]]),work.right-work.left);
  int height=std::min<int>(px(widths[prefs[P::Size]]*9/14),work.bottom-work.top);
  auto title=preview.empty()? L"LX Music Light  ·  我的音乐" : L"LX Music Light  ·  歌单预览（修改仅本次有效）";
  mainWindow=CreateWindowExW(0,wc.lpszClassName,title,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
      work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,
      width,height,nullptr,nullptr,instance,nullptr);
  if (!mainWindow) throw std::runtime_error("无法创建播放器窗口");
  dpi=GetDpiForWindow(mainWindow);
  createControls();
  g_shell.initialize(mainWindow);
  g_shell.apply(prefs);
  if (preview.empty() && audio.empty()) restorePlayback();
  if (!audio.empty()) {
    std::string error;
    if (player.start(audio,&error,prefs.logDirectory()/L"lx-music-native-test.log")) {
      current=Track{"",lx::storage::utf8Path(audio.stem()),"","","",lx::storage::utf8Path(audio),""};
      SetWindowTextW(controls[Play],L"暂停");
    } else status(toWide(error));
  }
  if (preview.empty() && audio.empty()) applyKeys(true);
  ShowWindow(mainWindow,show);
  if (prefs[P::Fullscreen]) toggleFull();
  UpdateWindow(mainWindow);
  SetTimer(mainWindow,1,200,nullptr);
  MSG m{};
  while (GetMessageW(&m,nullptr,0,0)>0) {
    if (settings.capture>=0 && (m.message==WM_LBUTTONDOWN || m.message==WM_RBUTTONDOWN)) {
      settings.capture=-1;
      applyKeys(true);
    }
    if (m.message==WM_KEYDOWN || m.message==WM_SYSKEYDOWN) {
      try { if (keyDown(m)) continue; }
      catch (const std::exception& e) {
        applyKeys(true);
        status(L"快捷键操作失败  "+toWide(e.what()));
        continue;
      }
    }
    if (onlineView && m.message==WM_KEYDOWN && m.wParam==VK_RETURN && m.hwnd==controls[Search]) {
      SendMessageW(controls[Submit],BM_CLICK,0,0);
      continue;
    }
    if (m.message==WM_KEYDOWN && m.wParam==VK_RETURN && m.hwnd==controls[Songs]) {
      SendMessageW(mainWindow,WM_COMMAND,MAKEWPARAM(baseId+Songs,LBN_DBLCLK),reinterpret_cast<LPARAM>(m.hwnd));
      continue;
    }
    if (m.message==WM_KEYDOWN && m.wParam==VK_TAB) {
      SetFocus(GetNextDlgTabItem(mainWindow,GetFocus(),GetKeyState(VK_SHIFT)<0));
      continue;
    }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  if (keepAwake) SetThreadExecutionState(ES_CONTINUOUS);
  finishPlaybackLog();
  downloads.cancel();
  stream.stop();
  player.stop();
  playbackLog.shutdown();
  jobs.shutdown();
  downloads.shutdown();
  pollDownloads();
  activeSource.reset();
  g_shell.shutdown();
  for (auto font:{normalFont,smallFont,boldFont,titleFont,compactFont}) DeleteObject(font);
  UnregisterClassW(wc.lpszClassName,instance);
  for (auto brush:{darkBrush,sideBrush,footerBrush,panelBrush}) DeleteObject(brush);
  library.reset();
  return static_cast<int>(m.wParam);
}
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\LXMusicNative.SingleInstance");
  if (!mutex || GetLastError()==ERROR_ALREADY_EXISTS) {
    if (mutex) CloseHandle(mutex);
    return 0;
  }
  int result=1;
  Gdiplus::GdiplusStartupInput gdip;
  ULONG_PTR token{};
  auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  try {
    if (FAILED(hr)) throw std::runtime_error("无法初始化 COM");
    if (Gdiplus::GdiplusStartup(&token,&gdip,nullptr)!=Gdiplus::Ok) throw std::runtime_error("无法初始化图形组件");
    result=run(instance,show);
  } catch (const std::exception& error) {
    MessageBoxW(nullptr,toWide(error.what()).c_str(),L"LX Music Light",MB_ICONERROR);
  }
  if (token) Gdiplus::GdiplusShutdown(token);
  if (SUCCEEDED(hr)) CoUninitialize();
  CloseHandle(mutex);
  return result;
}
#endif







