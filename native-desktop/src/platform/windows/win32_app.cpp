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
#include <sstream>
#include <iomanip>
#include <winhttp.h>
#include <cstdlib>
#include <chrono>
#include "../../audio/wav_player.h"
#include <memory>
#include <optional>
#include <windowsx.h>
#include <shlobj.h>
#include "storage/playlist_store.h"
#include "windows_shell.h"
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
std::vector<std::pair<double,std::wstring>> g_lyrics;
std::wstring toWide(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L' ');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
std::wstring urlEncode(const std::wstring& input){const wchar_t* hex=L"0123456789ABCDEF";std::wstring out;for(wchar_t c:input){if((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')||c==L'-'||c==L'_'||c==L'.')out+=c;else if(c==L' '){out+=L"%20";}else{out+=L'%';out+=hex[(c>>4)&15];out+=hex[c&15];}}return out;}
std::filesystem::path lyricCachePath(const std::filesystem::path& audio){wchar_t buf[MAX_PATH]{};GetEnvironmentVariableW(L"LOCALAPPDATA",buf,MAX_PATH);auto dir=std::filesystem::path(buf)/L"LX Music Native"/L"lyrics";std::error_code ec;std::filesystem::create_directories(dir,ec);auto key=std::to_wstring(std::hash<std::wstring>{}(audio.wstring()));return dir/(key+L".lrc");}
void clearLyricsCache(){wchar_t buf[MAX_PATH]{};GetEnvironmentVariableW(L"LOCALAPPDATA",buf,MAX_PATH);std::error_code ec;std::filesystem::remove_all(std::filesystem::path(buf)/L"LX Music Native"/L"lyrics",ec);}
std::string httpGet(const wchar_t* host,const std::wstring& path){
 HINTERNET session=WinHttpOpen(L"LX-Music-Native/1.0",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,nullptr,nullptr,0);if(!session)return{};
 WinHttpSetTimeouts(session,3000,3000,5000,5000);HINTERNET conn=WinHttpConnect(session,host,INTERNET_DEFAULT_HTTPS_PORT,0);
 HINTERNET req=conn?WinHttpOpenRequest(conn,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE):nullptr;std::string body;
 if(req&&WinHttpSendRequest(req,WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,0,0)&&WinHttpReceiveResponse(req,nullptr)){DWORD avail=0;while(WinHttpQueryDataAvailable(req,&avail)&&avail){std::string part(avail,'\0');DWORD got=0;if(!WinHttpReadData(req,part.data(),avail,&got)||!got)break;part.resize(got);body+=part;}}
 if(req)WinHttpCloseHandle(req);if(conn)WinHttpCloseHandle(conn);WinHttpCloseHandle(session);return body;
}
std::string jsonString(const std::string& body,const std::string& field){auto key=body.find("\""+field+"\":\"");if(key==std::string::npos)return{};key+=field.size()+4;std::string out;for(;key<body.size();++key){if(body[key]=='"')break;if(body[key]=='\\'&&key+1<body.size()){char n=body[++key];out+=n=='n'?'\n':(n=='r'?'\r':n);}else out+=body[key];}return out;}
bool writeLyricsCache(const std::filesystem::path& audio,const std::string& lyrics){if(lyrics.empty())return false;auto target=lyricCachePath(audio),tmp=target;tmp+=L".tmp";std::ofstream out(tmp,std::ios::binary|std::ios::trunc);if(!out)return false;bool hasTimestamp=lyrics.find('[')!=std::string::npos&&lyrics.find(']')!=std::string::npos;std::istringstream lines(lyrics);std::string line;int sec=0;while(std::getline(lines,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(hasTimestamp)out<<line<<"\n";else{out<<"["<<std::setfill('0')<<std::setw(2)<<sec/60<<":"<<std::setw(2)<<sec%60<<".00]"<<line<<"\n";sec+=5;}}out.close();std::error_code ec;std::filesystem::rename(tmp,target,ec);if(ec){std::filesystem::remove(target,ec);std::filesystem::rename(tmp,target,ec);}return !ec;}
bool fetchOnlineLyrics(const std::filesystem::path& audio,std::string title,std::string artist){auto clean=[](std::string s){auto p=s.find("  [");if(p!=std::string::npos)s.erase(p);return s;};title=clean(title);artist=clean(artist);if(title.empty())return false;auto artistW=urlEncode(toWide(artist)),titleW=urlEncode(toWide(title));std::string lyrics=jsonString(httpGet(L"lrclib.net",L"/api/get?artist_name="+artistW+L"&track_name="+titleW),"syncedLyrics");if(lyrics.empty())lyrics=jsonString(httpGet(L"api.lyrics.ovh",L"/v1/"+artistW+L"/"+titleW),"lyrics");return writeLyricsCache(audio,lyrics);}
void loadLyrics(const std::filesystem::path& audio,const std::string& title,const std::string& artist,bool forceOnline=false){
 g_lyrics.clear();
 auto path=audio; path.replace_extension(L".lrc");
 std::ifstream in(path,std::ios::binary);
 // Starting a song must not stall the playlist UI on a synchronous HTTP request.
 if (!in && !forceOnline) {
   path=lyricCachePath(audio);
   std::error_code ec;
   auto modified=std::filesystem::last_write_time(path,ec);
   if (!ec && std::filesystem::file_time_type::clock::now()-modified < std::chrono::hours(24*30))
     in.open(path,std::ios::binary);
 }
 if (!in && forceOnline && fetchOnlineLyrics(audio,title,artist))
   in.open(lyricCachePath(audio),std::ios::binary);
 if (!in) { g_shell.setLyrics(L"暂无歌词"); return; }
 std::string raw((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
 if(raw.size()>=3&&(unsigned char)raw[0]==0xEF&&(unsigned char)raw[1]==0xBB&&(unsigned char)raw[2]==0xBF)raw.erase(0,3);
 double offset=0.0; std::istringstream lines(raw); std::string line;
 while(std::getline(lines,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.rfind("[offset:",0)==0){auto p=line.find(':');auto e=line.find(']',p);if(e!=std::string::npos)try{offset=std::stod(line.substr(p+1,e-p-1))/1000.0;}catch(...){ } continue;}
  std::size_t cursor=0; std::vector<double> stamps;
  while(cursor<line.size()&&line[cursor]=='['){auto e=line.find(']',cursor);if(e==std::string::npos)break;auto stamp=line.substr(cursor+1,e-cursor-1);auto colon=stamp.find(':');if(colon!=std::string::npos)try{stamps.push_back(std::stod(stamp.substr(0,colon))*60.0+std::stod(stamp.substr(colon+1))+offset);}catch(...){ }cursor=e+1;}
  if(stamps.empty())continue;auto text=toWide(line.substr(cursor));for(double sec:stamps)g_lyrics.push_back({std::max(0.0,sec),text});
 }
 std::sort(g_lyrics.begin(),g_lyrics.end(),[](const auto& a,const auto& b){return a.first<b.first;});
 g_shell.setLyrics(g_lyrics.empty()?L"暂无歌词":g_lyrics.front().second);
}

constexpr COLORREF background = RGB(26,29,36), sidebar = RGB(20,23,29), footer = RGB(32,36,44);
constexpr COLORREF panel = RGB(43,48,58), highlight = RGB(67,59,46), accent = RGB(255,183,86);
constexpr COLORREF primary = RGB(241,243,248), muted = RGB(159,169,185);
constexpr int baseId = 300;
HWND mainWindow{}, controls[ControlCount]{};
HFONT normalFont{}, titleFont{}, smallFont{}, boldFont{};
HBRUSH darkBrush{}, sideBrush{}, footerBrush{}, panelBrush{};
int dpi = 96;
Layout layout(1100,700);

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
using Task=UiJobs::Kind;
namespace online=lx::online;
bool onlineView=false;
std::vector<Track> results,searchQueue;
std::wstring lastQuery,searchMessage;
unsigned searchPage=1;
Control platform=Combined;
constexpr std::array platformIds{"all","wy","tx","kg","kw","mg"};
constexpr std::array platformNames{L"综合",L"网易云",L"QQ",L"酷狗",L"酷我",L"咪咕"};
std::wstring platformName(const std::string& id) {
  auto it=std::find(platformIds.begin(),platformIds.end(),id);
  if (it!=platformIds.end()) return platformNames[it-platformIds.begin()];
  return id=="local" ? L"本地" : id.empty() ? L"未知" : toWide(id);
}
constexpr std::array qualities{"auto","128k","320k","flac","flac24bit"};
constexpr std::array qualityNames{L"自动",L"128 kbps",L"320 kbps",L"FLAC",L"24 bit FLAC"};
const std::vector<Track>& displayed() { return onlineView ? results : songs; }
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
  toggle(Collect,onlineView && t);
  toggle(Download,onlineView && (t || jobs.busy(Task::Download)));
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
  if (onlineView) {
    lastQuery=textOf(controls[Search]);
    visible.clear();
    onlineView=false;
    resize();
    SetWindowTextW(controls[Search],L"");
    filter();
  }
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

void resetPlayer() {
  jobs.cancel(Task::Playback);
  stream.stop();
  player.stop();
  playback.reset();
  current.reset();
  playingList.clear();
  g_lyrics.clear();
  g_shell.setLyrics(L"暂无歌词");
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  SetWindowTextW(controls[Play],L"播放");
  status(L"双击歌曲开始播放");
  InvalidateRect(controls[Songs],nullptr,FALSE);
}
std::string quality() {
  auto q=library->option("online.quality");
  return q.empty() ? "auto" : q;
}
std::shared_ptr<online::SourceSession> activeSource;
std::shared_ptr<std::atomic_int> sourceCountdown;
bool warnedDuration=false;
std::shared_ptr<online::SourceSession> selectedSource() {
  if (activeSource) return activeSource;
  auto name=library->option("online.name");
  auto code=library->option("online.script."+name);
  if (code.empty()) throw std::runtime_error("请先在左侧「音源设置」导入可信的 LX 音源脚本");
  activeSource=std::make_shared<online::SourceSession>(online::Script{name,std::move(code)});
  return activeSource;
}
std::string metadata(const Track& t) {
  auto data=t.onlineJson.empty() ? library->onlineMetadata(t.id) : t.onlineJson;
  if (data.empty() || data=="{}") throw std::runtime_error("歌曲来源信息不完整，请重新搜索");
  return data;
}
float volume() {return SendMessageW(controls[Volume],TBM_GETPOS,0,0)/100.0f;}
void playbackFailed(const std::wstring& reason) {
  if (activeSource) activeSource->clearCache();
  if (current) {
    auto name=toWide(library->option("online.name"));
    lastFailure=PlaybackFailure{*current,playingList,
        titleOf(*current)+L"  ·  "+platformName(current->source)+L"\n音源文件  "+name+
        L"\n\n"+reason+L"\n\n可从「音源设置」选择已导入的其他可信音源重试。"};
  }
  resetPlayer();
  status(L"播放失败（点击查看）  "+reason);
}
void startOnline(const Track& t,const std::string& list) {
  warnedDuration=false;
  auto script=selectedSource();
  auto data=metadata(t);
  current=t;
  playingList=list;
  g_lyrics.clear();
  g_shell.setLyrics(L"暂无歌词");
  player.stop();
  stream.stop();
  status(L"正在解析音源   "+titleOf(t));
  SetWindowTextW(controls[Play],L"取消");
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  InvalidateRect(controls[Songs],nullptr,FALSE);
  sourceCountdown=std::make_shared<std::atomic_int>(-1);
  jobs.start(Task::Playback,[script=std::move(script),data=std::move(data),q=quality(),remaining=sourceCountdown](std::stop_token stop) {
    auto resolved=script->resolvePlayback(data,q,[stop](const auto& req){return online::request(req,stop);},stop,
                                         [remaining](int seconds){remaining->store(seconds);});
    online::validateStream(resolved.url);
    return [url=std::move(resolved.url)]{
      if (!stream.start(toWide(url),volume())) throw std::runtime_error("无法打开音频流");
      status(L"连接音频流…");
    };
  },[](const auto& error){playbackFailed(toWide(error));});
}
void playTrack(const Track& song, const std::string& list) {
  lastFailure.reset();
  if (song.filePath.empty() && song.source!="local") {
    try { startOnline(song,list); }
    catch (const std::exception& e) {resetPlayer();status(toWide(e.what()));}
    return;
  }
  jobs.cancel(Task::Playback);
  stream.stop();
  const fs::path path(toWide(song.filePath));
  std::error_code ec;
  if (path.empty() || !fs::is_regular_file(path,ec)) {
    resetPlayer();
    status(path.empty() ? L"该歌曲没有本地文件路径" : L"找不到文件   " + titleOf(song));
    return;
  }
  std::string error;
  if (!player.start(path,&error)) {
    resetPlayer();
    status(L"播放失败   " + toWide(error));
    return;
  }
  current = song;
  playingList = list;
  player.setVolume(SendMessageW(controls[Volume],TBM_GETPOS,0,0)/100.0f);
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,0);
  SetWindowTextW(controls[Play],L"暂停");
  InvalidateRect(controls[Songs],nullptr,FALSE);
  loadLyrics(path,song.title,song.artist);
}
void playDisplayed(const Track& song) {
  playback.reset();
  if (onlineView) searchQueue=results;
  else searchQueue.clear();
  playTrack(song,onlineView ? "@search" : activeList);
}
void step(Advance event) {
  // Keep playback attached to the originating list, even while browsing another list.
  std::vector<Track> other;
  auto id=playingList;
  if (id.empty()) {
    id=onlineView ? "@search" : activeList;
    if (onlineView) searchQueue=results;
  }
  if (id!=activeList && id!="@search") other=library->tracks(id);
  const auto& queue=id=="@search" ? searchQueue : id==activeList ? songs : other;
  auto it = std::find_if(queue.begin(),queue.end(),[](const auto& t){ return current && current->id==t.id; });
  std::optional<std::size_t> index;
  if (it!=queue.end()) index=static_cast<std::size_t>(it-queue.begin());
  auto next=playback.next(playMode,queue.size(),index,event);
  if (next) playTrack(queue[*next],id);
  else {
    resetPlayer();
    status(L"播放已结束");
  }
}
void playOrPause() {
  if (jobs.busy(Task::Playback) || stream.opening()) { resetPlayer(); return; }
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
  return std::to_wstring(seconds/60)+L":"+(seconds%60<10 ? L"0" : L"")+std::to_wstring(seconds%60);
}
void tick() {
  jobs.poll();
  if (!current) return;
  if (jobs.busy(Task::Playback)) {
    int seconds=sourceCountdown ? sourceCountdown->load() : -1;
    if (seconds>0) status(L"音源限流（429）  "+std::to_wstring(seconds)+L" 秒后重试一次，可取消");
    if (seconds==0) status(L"正在重试   "+titleOf(*current));
    return;
  }
  bool remote=stream.active();
  if (stream.failed()) {playbackFailed(L"已解析播放地址，但 Windows 无法播放该音频流，请检查链接有效期或音频格式");return;}
  if (stream.opening()) return;
  if (remote && textOf(controls[Play])==L"取消") SetWindowTextW(controls[Play],L"暂停");
  auto pos=remote ? stream.positionMs() : player.positionFrames();
  auto total=remote ? stream.durationMs() : player.totalFrames();
  auto rate=remote ? 1000u : player.sampleRate();
  if (remote ? stream.ended() : total && pos>=total && !player.paused()) {
    if (!playingList.empty()) step(Advance::Finished);
    else resetPlayer();
    return;
  }
  if (!rate) return;
  auto elapsed=pos/rate;
  if (!g_lyrics.empty()) {
    std::wstring line=g_lyrics.front().second;
    for (const auto& item:g_lyrics) if (item.first<=elapsed) line=item.second;
    g_shell.setLyrics(line);
  }
  auto label = timeText(elapsed)+L" / "+(total ? timeText(total/rate) : L"--:--")+L"     "+titleOf(*current);
  if (remote && lx::core::durationMismatch(current->duration,total/rate)) {
    if (!warnedDuration && activeSource) activeSource->clearCache();
    warnedDuration=true;
    label=L"时长与目录不符  ·  "+label;
  }
  if (label!=textOf(controls[Status])) status(label);
  if (total) SendMessageW(controls[Seek],TBM_SETPOS,TRUE,static_cast<LPARAM>(1000.0*pos/total));
  g_shell.setTaskbarProgress(pos,total,remote ? stream.paused() : player.paused());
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
  auto title=std::wstring(modeNames.at(static_cast<std::size_t>(playMode)))+L"  ▾";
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
  MessageBoxW(mainWindow,L"歌单已导出，文件中仅包含歌曲信息和路径。",L"LX Music",MB_ICONINFORMATION);
}

void onlineError(const std::string& error) {
  MessageBoxW(mainWindow,toWide(error).c_str(),L"在线音乐",MB_ICONWARNING);
}
void showSource() {
  auto name=library->option("online.name");
  SetWindowTextW(controls[Sources],name.empty() ? L"音源设置  ▾" : (L"音源  ·  "+toWide(name)).c_str());
  InvalidateRect(controls[Sources],nullptr,TRUE);
}
void cancelSourceJobs() {
  activeSource.reset();
  if (jobs.busy(Task::Playback) || stream.opening()) resetPlayer();
  if (jobs.busy(Task::Download)) {
    jobs.cancel(Task::Download);
    SetWindowTextW(controls[Download],L"下载");
    status(L"已取消下载");
    updateActions();
  }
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
  for (std::size_t i=0;i<names.size();++i) {
    auto label=toWide(names[i]);
    std::replace(label.begin(),label.end(),L'&',L'＆');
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
  if (jobs.busy(Task::Download)) AppendMenuW(menu,MF_STRING,4,L"取消当前下载");
  auto choice=popup(Sources,menu);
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
  if (choice==3 && MessageBoxW(mainWindow,L"移除保存的脚本副本？原文件不受影响。",
      L"音源设置",MB_YESNO|MB_DEFBUTTON2)==IDYES) library->removeSource(active);
  if (choice==4) {jobs.cancel(Task::Download);SetWindowTextW(controls[Download],L"下载");status(L"已取消下载");}
  if (choice>=100 && valid((choice-100)/2,names.size()))
    library->setOption("online.name",names[(choice-100)/2]);
  if (valid(choice-10,qualities.size())) library->setOption("online.quality",qualities[choice-10]);
  if (library->option("online.name")!=active) cancelSourceJobs();
  showSource();
  if (choice>=100 && (choice&1) && lastFailure) {
    auto retry=*lastFailure;
    if (retry.list!="@search" && library->onlineMetadata(retry.track.id).empty()) {
      lastFailure.reset();
      status(L"原歌曲已移出歌单，请重新选择");
      return;
    }
    playTrack(retry.track,retry.list);
  }
}
void runSearch(unsigned page) {
  if (!onlineView) return;
  auto query=textOf(controls[Search]);
  if (query.find_first_not_of(L" \t\r\n")==std::wstring::npos) {
    SetFocus(controls[Search]);
    return;
  }
  auto id=platformIds[platform-Combined];
  jobs.start(Task::Search,[id,page,query=utf8(query)](std::stop_token stop) {
    auto found=online::searchPage(id,query,page,[stop](const auto& req){return online::request(req,stop);},stop);
    return [found=std::move(found)]() mutable {
      results=std::move(found.tracks);
      searchMessage=results.empty() ? L"没有找到歌曲" : L"";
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
  lastQuery=query;
  searchPage=page;
  results.clear();
  searchMessage=L"正在搜索…";
  filter();
}
void saveSearchResult(const Track& track,const lx::storage::Playlist& list) {
  bool added=library->saveOnline(list.id,track.onlineJson);
  if (added && list.id==activeList) songs=library->tracks(activeList);
  if (added && list.id==playingList) playback.reset();
  auto text=(added ? L"已保存到「" : L"歌曲已在「")+toWide(list.name)+L"」";
  MessageBoxW(mainWindow,text.c_str(),L"我的歌单",MB_ICONINFORMATION);
}
void collectResult() {
  if (!selectedTrack()) return;
  auto track=*selectedTrack();
  auto menu=CreatePopupMenu();
  for (std::size_t i=0;i<lists.size();++i) {
    auto label=toWide(lists[i].name);
    std::replace(label.begin(),label.end(),L'&',L'＆');
    AppendMenuW(menu,MF_STRING,i+1,label.c_str());
  }
  int selected=popup(Collect,menu)-1;
  if (valid(selected,lists.size())) saveSearchResult(track,lists[selected]);
}
void downloadTrack(Track track) {
  if (jobs.busy(Task::Download)) throw std::runtime_error("有下载正在进行，可在音源设置中取消");
  auto script=selectedSource();
  auto data=metadata(track);
  auto target=chooseFiles(mainWindow,Pick::Destination);
  if (target.empty()) return;
  auto name=titleOf(track)+(track.artist.empty() ? L"" : L" - "+toWide(track.artist));
  jobs.start(Task::Download,[script=std::move(script),data=std::move(data),q=quality(),dir=target.front(),name](std::stop_token stop) {
    auto resolved=script->resolve(data,q,[stop](const auto& req){return online::request(req,stop);},stop);
    auto file=online::download(resolved.url,dir,name,[stop](const auto& url,const auto& sink){
      online::transfer(url,sink,stop);
    },stop);
    return [file] {
      SetWindowTextW(controls[Download],L"下载");
      status(L"下载完成");
      MessageBoxW(mainWindow,file.c_str(),L"已保存音频文件",MB_ICONINFORMATION);
    };
  },[](const std::string& error){
    SetWindowTextW(controls[Download],L"下载");
    if (activeSource) activeSource->clearCache();
    status(L"下载失败");
    onlineError(error);
  });
  status(L"正在下载   "+name);
  SetWindowTextW(controls[Download],L"取消");
  updateActions();
}
void showOnline() {
  if (onlineView) {reloadLists();return;}
  visible.clear();
  onlineView=true;
  SendMessageW(controls[Lists],LB_SETCURSEL,-1,0);
  resize();
  SetWindowTextW(controls[Search],lastQuery.c_str());
  filter();
  SetFocus(controls[Search]);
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
      if (auto t=selectedTrack()) playDisplayed(*t);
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
    switch (id) {
      case Discover: showOnline(); break;
      case Sources: sourceMenu(); break;
      case Status:
        if (lastFailure) {
          auto details=lastFailure->details;
          MessageBoxW(mainWindow,details.c_str(),L"在线播放失败",MB_ICONWARNING);
        }
        break;
      case Submit: runSearch(1); break;
      case Collect: collectResult(); break;
      case Download:
        if (jobs.busy(Task::Download)) {
          jobs.cancel(Task::Download);
          SetWindowTextW(controls[Download],L"下载");
          status(L"已取消下载");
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
        if (!added) MessageBoxW(mainWindow,L"没有可添加的新歌曲，重复或不可用的文件已跳过。",L"LX Music",MB_ICONINFORMATION);
        else if (!current) status(L"已添加 "+std::to_wstring(added)+L" 首歌曲");
        break;
      }
      case Remove:
      case Up:
      case Down: {
        auto t=selectedTrack();
        if (!t) break;
        auto key=t->id;
        if (id==Remove) {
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
      case Previous: step(Advance::Previous); break;
      case Next: step(Advance::Next); break;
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
  auto menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,1,L"播放");
  if (onlineView || lists.size()>1) {
    auto destinations=CreatePopupMenu();
    for (std::size_t i=0;i<lists.size();++i) {
      if (!onlineView && lists[i].id==activeList) continue;
      auto name=toWide(lists[i].name);
      for (std::size_t at=0; (at=name.find(L'&',at))!=std::wstring::npos; at+=2) name.insert(at,1,L'&');
      AppendMenuW(destinations,MF_STRING,10+i,name.c_str());
    }
    AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(destinations),onlineView ? L"收藏到歌单" : L"添加到其他歌单");
  }
  if (selectedTrack()->source!="local") AppendMenuW(menu,MF_STRING,3,L"通过音源下载…");
  if (!onlineView) AppendMenuW(menu,MF_STRING,2,L"从歌单移除");
  int action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,mainWindow,nullptr);
  DestroyMenu(menu);
  if (action==1) command(Songs,LBN_DBLCLK);
  if (action==2) command(Remove,BN_CLICKED);
  if (action==3 && selectedTrack()) downloadTrack(*selectedTrack());
  if (action>=10 && valid(action-10,lists.size()) && selectedTrack()) {
    auto& dest=lists[action-10];
    if (onlineView) {saveSearchResult(*selectedTrack(),dest);return;}
    bool copied=library->copyTrack(selectedTrack()->id,dest.id);
    auto result=(copied ? L"已添加到“" : L"歌曲已存在于“")+toWide(dest.name)+L"”";
    MessageBoxW(mainWindow,result.c_str(),L"LX Music",MB_ICONINFORMATION);
  }
}

void tray(HWND hwnd, LPARAM message) {
  if (message==WM_LBUTTONUP) g_shell.toggleLyrics();
  if (message!=WM_RBUTTONUP) return;
  POINT point{};
  GetCursorPos(&point);
  HMENU menu=CreatePopupMenu();
  AppendMenuW(menu,MF_STRING,1,L"显示 / 隐藏桌面歌词");
  AppendMenuW(menu,MF_STRING | (current && !current->filePath.empty() ? 0 : MF_GRAYED),4,L"搜索歌词");
  AppendMenuW(menu,MF_STRING,3,L"清理歌词缓存");
  AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
  AppendMenuW(menu,MF_STRING,2,L"退出");
  SetForegroundWindow(hwnd);
  int action=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,point.x,point.y,0,hwnd,nullptr);
  DestroyMenu(menu);
  if (action==1) g_shell.toggleLyrics();
  if (action==2) PostMessageW(hwnd,WM_CLOSE,0,0);
  if (action==3) { clearLyricsCache(); g_shell.setLyrics(L"歌词缓存已清理"); }
  if (action==4 && current) loadLyrics(fs::path(toWide(current->filePath)),current->title,current->artist,true);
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
void columns(HDC dc, int x, int y, int w, int h, const Track* t=nullptr, unsigned number=0) {
  const bool playing=t && current && t->id==current->id;
  bool wide=w>=620;
  int time=x+w-66, source=time-64, artist=x+w*(wide ? 37 : 50)/100, album=x+60*w/100;
  auto color=playing ? accent : (t ? primary : muted);
  auto font=t ? normalFont : smallFont;
  label(dc,{x+2,y,44,h},playing ? L"▶" : (t ? std::to_wstring(number) : L"#"),
        smallFont,playing ? accent : muted,DT_CENTER);
  label(dc,{x+54,y,artist-x-66,h},t ? titleOf(*t) : L"歌曲",font,color);
  label(dc,{artist,y,(wide ? album : source)-artist-10,h},
        t ? (t->artist.empty() ? L"—" : toWide(t->artist)) : L"歌手",font,muted);
  if (wide) label(dc,{album,y,source-album-8,h},
        t ? (t->album.empty() ? L"—" : toWide(t->album)) : L"专辑",font,muted);
  label(dc,{source,y,60,h},t ? platformName(t->source) : L"来源",smallFont,muted,DT_CENTER);
  label(dc,{time,y,54,h},t ? (t->duration.empty() ? L"—" : toWide(t->duration)) : L"时长",
        smallFont,muted,DT_RIGHT);
}
void paint(HWND hwnd) {
  PAINTSTRUCT ps{};
  HDC dc=BeginPaint(hwnd,&ps);
  RECT r{};
  GetClientRect(hwnd,&r);
  int w=dp(r.right);
  auto& l=layout;
  fill(dc,r,background);
  fill(dc,bounds({0,0,l.side,l.footer}),sidebar);
  fill(dc,{0,px(l.footer),r.right,r.bottom},footer);
  fill(dc,{0,px(l.footer),r.right,px(l.footer)+1},panel);
  for (int i=0;i<4;++i) {
    int h=std::array<int,4>{10,24,17,9}[i];
    rounded(dc,bounds({18+i*6,37-h/2,4,h}),accent,4);
  }
  label(dc,{50,15,l.side-54,44},L"LX Music",boldFont,primary);
  label(dc,{20,150,l.side-30,28},L"我的歌单   "+std::to_wstring(lists.size()),smallFont,muted);
  int titleWidth=l.box[onlineView ? Combined : SortList].x-l.left-10;
  label(dc,{l.left,11,titleWidth,36},onlineView ? L"在线搜索" : listTitle,titleFont,primary);
  auto count=std::to_wstring(songs.size())+L" 首歌曲";
  if (visible.size()!=songs.size()) count=L"找到 "+std::to_wstring(visible.size())+L" 首   /   共 "+count;
  if (onlineView) count=L"第 "+std::to_wstring(searchPage)+L" 页   ·   "+std::to_wstring(results.size())+L" 首";
  if (onlineView && !results.empty() && !searchMessage.empty()) count+=L"   ·   "+searchMessage;
  label(dc,{l.left,47,titleWidth,20},count,smallFont,muted);
  label(dc,{w-174,l.footer+43,44,32},L"音量",smallFont,muted,DT_CENTER);
  auto search=l.box[Search];
  rounded(dc,bounds(search),panel,12);
  columns(dc,l.left,121,l.box[Songs].w-dp(GetSystemMetricsForDpi(SM_CXVSCROLL,dpi)),34);
  fill(dc,{px(l.left),px(155),px(l.right),px(155)+1},panel);
  EndPaint(hwnd,&ps);
}

void drawItem(const DRAWITEMSTRUCT& d) {
  auto dc=d.hDC;
  int w=dp(d.rcItem.right-d.rcItem.left), h=dp(d.rcItem.bottom-d.rcItem.top);
  int y=dp(d.rcItem.top);
  bool chosen=d.itemState & ODS_SELECTED;
  if (d.CtlType==ODT_BUTTON) {
    auto id=d.CtlID-baseId;
    fill(dc,d.rcItem,id==Create || id==Import || id==Discover || id==Sources ? sidebar : id>=Previous ? footer : background);
    bool focus=d.itemState & ODS_FOCUS, disabled=d.itemState & ODS_DISABLED;
    bool strong=id==Play || id==Add || id==Submit || (onlineView ? id==platform || id==Discover : id==Create);
    auto color=strong ? (chosen ? RGB(230,147,54) : accent)
                      : (chosen ? highlight : focus ? RGB(58,64,76) : panel);
    rounded(dc,d.rcItem,color,14);
    label(dc,{0,0,w,h},textOf(d.hwndItem),normalFont,disabled ? RGB(119,127,142) :
          strong ? sidebar : primary,DT_CENTER);
    return;
  }
  if (d.itemID==UINT_MAX) return;
  if (d.hwndItem==controls[Lists] && d.itemID<lists.size()) {
    fill(dc,d.rcItem,sidebar);
    if (chosen) rounded(dc,bounds({0,y+2,w,h-4}),highlight,12);
    label(dc,{12,y,w-23,h},toWide(lists[d.itemID].name),normalFont,chosen ? accent : primary);
  } else if (d.hwndItem==controls[Songs] && d.itemID<visible.size() && visible[d.itemID]<displayed().size()) {
    fill(dc,d.rcItem,chosen ? RGB(57,64,78) : (d.itemID%2 ? RGB(30,34,42) : background));
    columns(dc,0,y,w,h,&displayed()[visible[d.itemID]],d.itemID+1);
  }
}

LRESULT CALLBACK searchPrompt(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
  if (msg==WM_PAINT && GetFocus()!=hwnd && !GetWindowTextLengthW(hwnd)) {
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(hwnd,&ps);
    RECT r{};
    GetClientRect(hwnd,&r);
    fill(dc,r,panel);
    label(dc,{0,0,dp(r.right),dp(r.bottom)},onlineView ? L"搜索歌曲或歌手" :
          dp(r.right)>190 ? L"搜索歌名、歌手或专辑" : L"搜索歌单",normalFont,muted);
    EndPaint(hwnd,&ps);
    return 0;
  }
  if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS) InvalidateRect(hwnd,nullptr,TRUE);
  return DefSubclassProc(hwnd,msg,wp,lp);
}
LRESULT CALLBACK emptyList(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg==WM_PAINT && visible.empty()) {
    PAINTSTRUCT ps{};
    auto dc=BeginPaint(hwnd,&ps);
    RECT r{}; GetClientRect(hwnd,&r);
    fill(dc,r,background);
    int w=dp(r.right),y=dp(r.bottom)/2;
    if (onlineView) {
      label(dc,{0,y-27,w,26},searchMessage.empty() ? L"搜索在线音乐" : searchMessage,boldFont,primary,DT_CENTER);
      label(dc,{0,y+4,w,26},platform==Combined ? L"综合搜索网易云、酷狗和酷我。输入歌名或歌手后按回车。" :
            L"输入歌名或歌手后按回车。播放前请先设置音源。",smallFont,muted,DT_CENTER);
    } else {
      label(dc,{0,y-27,w,26},songs.empty() ? L"歌单里还没有歌曲" : L"没有找到匹配的歌曲",boldFont,primary,DT_CENTER);
      label(dc,{0,y+4,w,26},songs.empty() ? L"添加本地歌曲或文件夹，也可以从左侧导入歌单" :
            L"试试其他歌名、歌手或专辑",smallFont,muted,DT_CENTER);
    }
    EndPaint(hwnd,&ps);
    return 0;
  }
  return DefSubclassProc(hwnd,msg,wp,lp);
}

void resize() {
  if (!controls[Volume]) return;
  RECT r{};
  GetClientRect(mainWindow,&r);
  layout=Layout(dp(r.right),dp(r.bottom),onlineView);
  for (int i=0;i<ControlCount;++i) {
    auto b=layout.box[i];
    if (!b.w) {ShowWindow(controls[i],SW_HIDE); continue;}
    ShowWindow(controls[i],SW_SHOWNA);
    if (i==Search) { b.x+=10; b.w-=20; b.y+=7; b.h-=12; }
    RECT rect=bounds(b);
    MoveWindow(controls[i],rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,TRUE);
  }
  InvalidateRect(mainWindow,nullptr,FALSE);
}
void changeFonts() {
  auto set=[](HFONT& font,int size,int weight) {
    if (font) DeleteObject(font);
    font=CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
  };
  set(normalFont,14,FW_NORMAL);
  set(smallFont,13,FW_NORMAL);
  set(boldFont,18,FW_SEMIBOLD);
  set(titleFont,24,FW_BOLD);
  for (auto h:controls) SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(normalFont),TRUE);
  SendMessageW(controls[Lists],LB_SETITEMHEIGHT,0,px(40));
  SendMessageW(controls[Songs],LB_SETITEMHEIGHT,0,px(43));
}
void createControls() {
  auto make=[](Control id, const wchar_t* cls, const wchar_t* text, DWORD style) {
    controls[id]=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,0,0,mainWindow,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(baseId+id)),GetModuleHandleW(nullptr),nullptr);
    if (!controls[id]) throw std::runtime_error("无法创建播放器控件");
  };
  auto button=[&](Control id,const wchar_t* text) {
    make(id,L"BUTTON",text,WS_TABSTOP|BS_OWNERDRAW);
  };
  constexpr DWORD listStyle=WS_TABSTOP|WS_VSCROLL|LBS_NODATA|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY;
  button(Discover,L"在线搜索");
  button(Sources,L"音源设置  ▾");
  showSource();
  for (int i=Combined;i<=MG;++i) button(static_cast<Control>(i),platformNames[i-Combined]);
  button(Submit,L"搜索");
  button(Collect,L"加入歌单");
  button(Download,L"下载");
  button(PrevPage,L"上一页");
  button(NextPage,L"下一页");
  make(Lists,L"LISTBOX",L"我的歌单",listStyle);
  button(Create,L"＋  新建歌单");
  button(Import,L"导入歌单");
  button(SortList,L"排序 ▾");
  button(Duplicates,L"去重");
  button(ExportList,L"导出 ▾");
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
  make(Status,L"STATIC",L"双击歌曲开始播放",SS_CENTERIMAGE|SS_ENDELLIPSIS|SS_NOPREFIX|SS_NOTIFY);
  make(Seek,TRACKBAR_CLASSW,L"进度",WS_TABSTOP|TBS_NOTICKS);
  button(Mode,L"播放模式");
  playMode=library->playMode();
  showMode();
  make(Volume,TRACKBAR_CLASSW,L"音量",WS_TABSTOP|TBS_NOTICKS);
  SendMessageW(controls[Seek],TBM_SETRANGE,TRUE,MAKELONG(0,1000));
  SendMessageW(controls[Volume],TBM_SETRANGE,TRUE,MAKELONG(0,100));
  SendMessageW(controls[Volume],TBM_SETPOS,TRUE,100);
  changeFonts();
  resize();
  reloadLists();
}

LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) try {
  switch (msg) {
    case WM_DESTROY: PostQuitMessage(0); return 0;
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
    case WM_HOTKEY: command(wp==1 ? Play : wp==2 ? Previous : Next,BN_CLICKED); return 0;
    case WM_CONTEXTMENU:
      if (reinterpret_cast<HWND>(wp)==controls[Songs]) { songMenu(lp); return 0; }
      break;
    case WM_HSCROLL:
      if (reinterpret_cast<HWND>(lp)==controls[Volume]) {
        if (stream.active()) stream.setVolume(volume());
        else player.setVolume(volume());
      }
      if (reinterpret_cast<HWND>(lp)==controls[Seek] && current && !jobs.busy(Task::Playback) && !stream.opening()) {
        auto fraction=SendMessageW(controls[Seek],TBM_GETPOS,0,0)/1000.0;
        if (stream.active()) stream.seekFraction(fraction);
        else player.seekFraction(fraction);
      }
      return 0;
    case WM_TIMER: if (wp==1) tick(); return 0;
    case WM_APP+20: tray(hwnd,lp); return 0;
  }
  return DefWindowProcW(hwnd,msg,wp,lp);
} catch (const std::exception& error) {
  MessageBoxW(hwnd,toWide(error.what()).c_str(),L"LX Music",MB_ICONWARNING);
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
  wc.lpszClassName=L"LXMusicNativeWindow";
  wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
  wc.hbrBackground=darkBrush;
  RegisterClassW(&wc);
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  int width=std::min<int>(px(1120),work.right-work.left);
  int height=std::min<int>(px(720),work.bottom-work.top);
  auto title=preview.empty()? L"LX Music  ·  我的音乐" : L"LX Music  ·  歌单预览（修改仅本次有效）";
  mainWindow=CreateWindowExW(0,wc.lpszClassName,title,WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
      work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,
      width,height,nullptr,nullptr,instance,nullptr);
  if (!mainWindow) throw std::runtime_error("无法创建播放器窗口");
  dpi=GetDpiForWindow(mainWindow);
  createControls();
  g_shell.initialize(mainWindow);
  if (!audio.empty()) {
    std::string error;
    if (player.start(audio,&error,fs::temp_directory_path()/L"lx-music-native-test.log")) {
      current=Track{"",lx::storage::utf8Path(audio.stem()),"","","",lx::storage::utf8Path(audio),""};
      SetWindowTextW(controls[Play],L"暂停");
    } else status(toWide(error));
  }
  RegisterHotKey(mainWindow,1,0,VK_MEDIA_PLAY_PAUSE);
  RegisterHotKey(mainWindow,2,0,VK_MEDIA_PREV_TRACK);
  RegisterHotKey(mainWindow,3,0,VK_MEDIA_NEXT_TRACK);
  ShowWindow(mainWindow,show);
  UpdateWindow(mainWindow);
  SetTimer(mainWindow,1,200,nullptr);
  MSG m{};
  while (GetMessageW(&m,nullptr,0,0)>0) {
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
  jobs.shutdown();
  activeSource.reset();
  stream.stop();
  player.stop();
  g_shell.shutdown();
  for (auto font:{normalFont,smallFont,boldFont,titleFont}) DeleteObject(font);
  UnregisterClassW(wc.lpszClassName,instance);
  for (auto brush:{sideBrush,footerBrush,panelBrush}) DeleteObject(brush);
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
  auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  try {
    if (FAILED(hr)) throw std::runtime_error("无法初始化 COM");
    result=run(instance,show);
  } catch (const std::exception& error) {
    MessageBoxW(nullptr,toWide(error.what()).c_str(),L"LX Music",MB_ICONERROR);
  }
  if (SUCCEEDED(hr)) CoUninitialize();
  CloseHandle(mutex);
  return result;
}
#endif













