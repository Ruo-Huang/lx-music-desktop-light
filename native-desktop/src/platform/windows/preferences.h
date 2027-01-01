#pragma once
#include <windows.h>
#include <array>
#include <charconv>
#include <string>
#include <vector>
#include "storage/playlist_store.h"

namespace lx::platform {
constexpr UINT changePreference=WM_APP+24;
enum class Section { General, Player, Detail, Desktop, Download, Keys };
inline constexpr std::array sections{L"基本设置",L"播放设置",L"播放详情页",L"桌面歌词",L"下载设置",L"快捷键设置"};
enum class Pref {
  Animation, RandomEffect, Fullscreen, ToTray, Wallpaper, WallpaperOpacity, Timer, Size, FontSize, Font, NetCover, NetLyrics, LogDirectory, LogHistory, LogDuration,
  AutoPlay, Awake, Resume, ClearPlayed, Translation, Roman, Swap, SkipErrors, Traditional,
  Karaoke, Progress, Channels, PauseDevice, Quality, PlayFallback,
  Zoom, Delay, Drag, Align,
  Desktop, Lock, Top, Opacity, LyricSize, Unsung, Sung, Shadow, HideFull, DimPaused, DesktopDelay, LyricProgress, RefreshTop,
  Primary, DimHover, SingleLine, DesktopZoom, BoldWord, BoldLine, BoldExtra,
  Downloads, SkipExists, ByList, Directory, Concurrent, Fallback, Filename, EmbedArt, Embed,
  EmbedT, EmbedR, EmbedLX, Lrc, LrcT, LrcR, LrcLX, Encoding, LocalKeys, GlobalKeys, Count
};
struct Entry {
  const char* key;
  const wchar_t* label;
  int initial=0;
  std::vector<const wchar_t*> choices{};
  Pref parent=Pref::Count;
};
using P=Pref;
inline const Entry preferences[]{
  {"ui.animation",L"显示动画效果",1},
  {"ui.random",L"弹出层随机动画",0,{},P::Animation},
  {"ui.fullscreen",L"以全屏模式启动"},
  {"ui.tray",L"关闭窗口时最小化到系统托盘"},
  {"",L"软件背景"},
  {"ui.wallpaperOpacity",L"背景图片不透明度",1,{L"10%",L"20%",L"30%",L"40%"}},
  {"",L"定时暂停"},
  {"ui.size",L"窗口尺寸",2,{L"更小",L"小",L"中",L"大",L"更大",L"超大",L"巨大"}},
  {"ui.fontSize",L"字体大小",2,{L"更小",L"小",L"标准",L"大",L"更大",L"非常大"}},
  {"ui.font",L"字体"},
  {"network.cover",L"联网搜索专辑封面",1},
  {"network.lyrics",L"联网搜索歌词",1},
  {"log.path",L"播放日志目录"},
  {"log.history",L"记录播放历史（时间和歌名）"},
  {"log.duration",L"记录实际播放时长（不含暂停和跳过的时间）"},
  {"player.auto",L"启动软件后自动播放音乐"},
  {"player.awake",L"播放歌曲时阻止电脑休眠",1},
  {"player.resume",L"记住播放进度"},
  {"player.clear",L"在同一列表选歌时清空已播放记录",1},
  {"lyrics.translation",L"显示歌词翻译（如果可用）",1},
  {"lyrics.roman",L"显示歌词罗马音（如果可用）"},
  {"lyrics.swap",L"调换翻译与罗马音的位置"},
  {"player.skipErrors",L"播放错误时自动切换歌曲",1},
  {"lyrics.traditional",L"将播放与下载的中文歌词转换为繁体"},
  {"lyrics.karaoke",L"使用卡拉 OK 式逐字歌词（如果可用）"},
  {"player.taskbar",L"在任务栏上显示歌曲播放进度",1},
  {"player.channels",L"本地播放使用设备最大声道数（下首生效）"},
  {"player.pauseDevice",L"默认输出设备改变时暂停播放"},
  {"online.quality",L"播放与下载音质",0,{L"自动",L"128k",L"320k",L"FLAC",L"FLAC 24bit"}},
  {"online.playFallback",L"播放失败时按优先级尝试其他已导入的音源",1},
  {"detail.zoom",L"放大当前播放的歌词",1},
  {"detail.delay",L"延迟歌词滚动",1},
  {"detail.drag",L"拖拽歌词调整播放进度"},
  {"detail.align",L"歌词对齐方式",1,{L"居左",L"居中",L"居右"}},
  {"desktop.show",L"显示桌面歌词"},
  {"desktop.lock",L"锁定歌词并允许鼠标穿透"},
  {"desktop.top",L"使歌词总在其他窗口之上",1},
  {"desktop.opacity",L"歌词不透明度",90},
  {"desktop.size",L"歌词字号",24},
  {"desktop.unsung",L"未播放颜色",RGB(255,255,255)},
  {"desktop.sung",L"已播放颜色",RGB(70,230,166)},
  {"desktop.shadow",L"阴影颜色",RGB(22,39,35)},
  {"desktop.hideFull",L"全屏时自动隐藏歌词",1},
  {"desktop.dimPaused",L"暂停时提高歌词透明度",1},
  {"desktop.delay",L"延迟歌词滚动",1},
  {"desktop.progress",L"在任务栏上显示当前歌词进度"},
  {"desktop.refresh",L"自动刷新歌词置顶",0,{},P::Top},
  {"desktop.primary",L"不允许歌词窗口拖出主屏幕",1},
  {"desktop.dimHover",L"鼠标移入时提高歌词透明度"},
  {"desktop.noWrap",L"不允许歌词换行"},
  {"desktop.zoom",L"放大当前播放的歌词",1},
  {"desktop.boldWord",L"加粗逐字歌词",1},
  {"desktop.boldLine",L"加粗逐行歌词",1},
  {"desktop.boldExtra",L"加粗翻译、罗马音歌词",1},
  {"download.enabled",L"启用下载功能",1},
  {"download.skip",L"存在同名文件时跳过任务",1},
  {"download.byList",L"保存到以列表命名的子目录"},
  {"download.path",L"下载路径"},
  {"download.concurrent",L"同时下载任务数",1,{L"1",L"2",L"3",L"4",L"5",L"6"}},
  {"download.fallback",L"失败时尝试其他已导入的音源"},
  {"download.name",L"文件命名方式",0,{L"歌曲名 - 艺术家",L"艺术家 - 歌曲名",L"歌曲名"}},
  {"download.cover",L"嵌入封面",1},
  {"download.embed",L"嵌入歌词",1},
  {"download.embedT",L"同时嵌入翻译歌词",1,{},P::Embed},
  {"download.embedR",L"同时嵌入罗马音歌词",0,{},P::Embed},
  {"download.embedLX",L"同时嵌入 LX Music 逐字歌词",1,{},P::Embed},
  {"download.lrc",L"另存同名 LRC 歌词文件"},
  {"download.lrcT",L"同时写入翻译歌词",0,{},P::Lrc},
  {"download.lrcR",L"同时写入罗马音歌词",0,{},P::Lrc},
  {"download.lrcLX",L"同时写入 LX Music 逐字歌词",1,{},P::Lrc},
  {"download.encoding",L"歌词文件编码",0,{L"UTF-8",L"GBK"},P::Lrc},
  {"keys.local",L"启用软件内快捷键",1},
  {"keys.global",L"启用全局快捷键",1}
};
static_assert(std::size(preferences)==int(P::Count));
constexpr bool lyricColor(P id) {return id>=P::Unsung && id<=P::Shadow;}
constexpr bool lyricScale(P id) {return id==P::LyricSize || id==P::Opacity;}
constexpr int lyricMin(P id) {return id==P::LyricSize ? 14 : 10;}
constexpr int lyricMax(P id) {return id==P::LyricSize ? 60 : 100;}
constexpr int lyricStep(P id) {return id==P::LyricSize ? 2 : 5;}
inline constexpr std::array boundaries{P::Animation,P::AutoPlay,P::Zoom,P::Desktop,P::Downloads,P::LocalKeys,P::Count};
inline constexpr std::array qualities{"auto","128k","320k","flac","flac24bit"};
enum class Action { Toggle, Prev, Next, Rewind, Forward, Dislike, Focus, Minimize, Exit, Show, Louder, Quieter, Mute, Favorite, Count };
struct Binding {
  const char* key;
  const wchar_t* name;
  int local,global;
};
constexpr int chord(int vk,int mods=0) {return vk|(mods<<8);}
inline constexpr Binding bindings[]{
  {"play",L"播放 / 暂停",VK_F5,chord(VK_F5,MOD_ALT)},
  {"prev",L"上一首",0,chord('B',MOD_ALT)},
  {"next",L"下一首",0,chord('F',MOD_ALT)},
  {"rewind",L"快退 5 秒",0,0},{"forward",L"快进 5 秒",0,0},
  {"dislike",L"不喜欢这首歌",0,0},{"focus",L"聚焦搜索框",VK_F2,0},
  {"min",L"最小化 / 还原",chord(VK_DOWN,MOD_ALT),0},{"exit",L"退出程序",0,0},
  {"show",L"显示 / 隐藏程序",0,chord('M',MOD_CONTROL|MOD_ALT)},
  {"up",L"增加音量",0,chord('U',MOD_ALT)},{"down",L"减少音量",0,chord('D',MOD_ALT)},
  {"mute",L"静音切换",0,0},{"favorite",L"收藏歌曲",0,chord('L',MOD_CONTROL|MOD_ALT)}
};
static_assert(std::size(bindings)==int(Action::Count));
inline std::string keyName(int idx) {
  return std::string(idx<int(Action::Count) ? "local." : "global.")+bindings[idx%int(Action::Count)].key;
}
struct Preferences {
  std::array<int,int(P::Count)> values{};
  std::array<int,2*int(Action::Count)> keys{};
  std::wstring font,dir,logDir;
  std::filesystem::path logDirectory() const;
  int& operator[](P id){return values[int(id)];}
  int operator[](P id) const {return values[int(id)];}
  Preferences() {
    for (int i=0;i<int(P::Count);++i) values[i]=preferences[i].initial;
    for (int i=0;i<int(Action::Count);++i) {
      keys[i]=bindings[i].local;
      keys[i+int(Action::Count)]=bindings[i].global;
    }
  }
  void load(storage::PlaylistStore& db);
  void save(storage::PlaylistStore& db,P id) const;
};
}
