# 洛雪音乐轻量版 · LX Music Light

**Windows 11 x64 · C++20 · Win32 · WASAPI**

这是洛雪音乐桌面版的 Windows 原生重构分支。主窗口、播放、歌单和下载都在一个原生进程中运行。启动和构建原生版无需 Electron、Chromium、WebView 或 Node.js。脚本音源由进程内的 QuickJS-ng 按需加载。

[快速上手](#快速上手) · [总体架构](#总体架构) · [实现路径](#实现路径) · [本地构建](#本地构建) · [版本改进日志](docs/native-roadmap.md#版本改进日志) · [双窗口实播与内存](docs/native-soak-v5.4.md) · [稳定性检查](docs/native-stability.md) · [原生使用手册](native-desktop/README.md) · [原版 README](#原版洛雪音乐桌面版-readme)

![LX Music Light 的歌单页，背景和曲目均为测试示例](docs/images/native-light-v5.5.png)

**v5.5** 在侧栏、窗口和托盘启用 Light 图标。进入「设置 → 基本设置 → 软件背景」[导入本地图片](native-desktop/README.md#软件背景)，可调不透明度或一键恢复默认。

## 快速上手

1. 在 [Windows 原生构建记录](https://github.com/Ruo-Huang/lx-music-desktop-light/actions/workflows/native-build.yml) 中选择需要的提交，下载对应的 `lx-music-native-windows-<提交号>`，解压并[校验 SHA-256](docs/native-validation.md#核对云端构建)。开发中的改动可以按下文直接构建。
2. 启动 `lx-music-native-win64.exe`，在「我的列表」添加音频、文件夹或导入 LXMC 歌单。首次运行会在 `%LOCALAPPDATA%\LX Music Native\playlists.db` 建立独立的原生库。
3. 双击歌曲播放。底栏可拖动进度、调整音量和选择五种播放模式。点封面或歌名打开[双栏详情](native-desktop/README.md#播放详情)，点「词」打开[桌面歌词工具栏](native-desktop/README.md#桌面歌词)。
4. 「在线搜索」可查单曲和公开歌单。在线播放和下载需在「设置 → 音源设置」导入可信且有权使用的 LX 脚本。可设置[音源优先级](native-desktop/README.md#音源优先级)，播放失败时默认依次换源。脚本可以访问网络，副本以明文保存在当前库中。请勿分享包含个人配置的数据库。

想独立试用时，先退出其他原生实例，在可写目录运行 `.\lx-music-native-win64.exe --library .\demo.db`。歌单导入生成副本，移出歌曲不会删除音频文件。原版的整库设置、收藏和下载历史仍需单独核对，迁移前请[保留原库备份](docs/database-compatibility.md)。

## 这一版有什么变化

| 入口 | 主要操作 |
|---|---|
| 基本设置 | 自定义背景、七档窗口尺寸、六档字号、系统字体、全屏启动、关闭到托盘、弹出动画和定时暂停。封面与歌词可分别关闭联网。可选[播放日志](native-desktop/README.md#播放日志)，目录、历史与时长可分别设置。 |
| 播放设置 | 自动播放、记忆进度、播放防休眠、设备改变暂停、出错切歌、随机播放记录、音质和任务栏进度。 |
| 播放详情页 | 封面与歌词分栏、字段和歌词复制、冻结浏览、加入指定歌单、放大、对齐和拖动跳转。支持翻译、罗马音、繁体和 LX 逐字高亮。 |
| 桌面歌词 | 字号、不透明度、未播放与已播放颜色、阴影色、拖动和锁定、置顶、全屏隐藏、暂停或悬停时淡化、限制主屏、分类型加粗和当前歌词进度。 |
| 下载设置 | 1–6 个并发任务、同名跳过或加序号、按列表分目录、三种命名、可选换源、嵌入封面与歌词、另存 UTF-8 或 GBK 歌词。 |
| 快捷键设置 | 软件内和全局快捷键分别启用、录入和清除。支持播放、切歌、快进快退、音量、收藏、搜索、窗口和退出。 |

功能边界及尚待实机验证的内容见[功能矩阵](docs/feature-matrix.md)和[验收记录](docs/native-validation.md)。原版侧栏中的数据同步、开放 API 和自动更新仍在[后续路线](docs/native-roadmap.md)中。

## 总体架构

```text
Win32 消息循环、GDI / GDI+ 绘制、设置与歌词窗口
 ├─ 播放顺序、筛选、排序与去重 ── SQLite 原生库 ── LXMC / JSON
 ├─ 本地播放线程 ── WAV / dr_flac / Media Foundation ── WASAPI
 ├─ 在线目录与音源 ── QuickJS-ng + WinHTTP ── Media Foundation 在线流
 └─ 后台任务 ── 封面与歌词、下载队列、TagLib 标签写入
```

| 职责 | 代码入口 | 工作方式 |
|---|---|---|
| 交互和系统集成 | [主窗口](native-desktop/src/platform/windows/win32_app.cpp) · [设置视图](native-desktop/src/platform/windows/settings_view.cpp) · [桌面功能](native-desktop/src/platform/windows/windows_shell.cpp) | 主线程处理消息和数据库写入，列表按可见行绘制。取消或过期的后台查询不会替换当前歌曲。 |
| 本地播放日志 | [记录与异步写入](native-desktop/src/platform/windows/playback_log.cpp) | 按实际播放进度统计，两个开关默认关闭。后台线程按顺序追加 UTF-8 文本。 |
| 歌单与偏好 | [播放队列](native-desktop/src/core/playlist.cpp) · [存储](native-desktop/src/storage/playlist_store.cpp) · [设置定义](native-desktop/src/platform/windows/preferences.h) | 以独立库保存歌单顺序、偏好和下载记录。导出歌单不携带脚本。 |
| 本地音频 | [播放线程](native-desktop/src/audio/wav_player.cpp) · [设备输出](native-desktop/src/audio/wasapi_output.cpp) | 按设备缓冲的剩余空间写入交错浮点帧。用已写帧减去设备排队帧计算进度，等待尾帧播完再切歌。 |
| 在线音频 | [脚本会话](native-desktop/src/online/runtime.cpp) · [网络传输](native-desktop/src/online/transport.cpp) · [流播放](native-desktop/src/audio/stream_player.cpp) | 搜索结果保留 LX 元数据。使用音源时复用会话，临时播放地址只缓存在内存。 |
| 歌词与下载 | [歌词格式](native-desktop/src/platform/windows/lyrics.cpp) · [下载队列](native-desktop/src/platform/windows/download_queue.cpp) | 一份时间轴驱动底栏、详情和桌面歌词。下载分块写临时文件，完成标签处理后再发布到目标路径。 |

## 实现路径

1. **先迁移数据和窗口。** 保留原版 `src/` 作为接口与格式对照，在 `native-desktop/` 建立独立的 CMake 构建目标，用 Win32 接管窗口、托盘、快捷键和任务栏。
2. **分开本地与在线路径。** 本地音频交给独立播放线程，在线流异步打开。用 QuickJS-ng 实现所需的 LX 脚本接口，网络请求由 WinHTTP 处理。
3. **消除整曲 PCM 缓冲。** PCM WAV 和 FLAC 每块最多 4,096 帧，MP3 等格式逐个读取 Media Foundation 样本。共享模式 WASAPI 处理重采样。FLAC 使用帧索引精确跳转。
4. **按功能回归。** 用隔离库验证 LXMC 往返、设置持久化、下载和歌词。用屏幕外窗口、静音音频及本机回环流检查交互和播放。

### 内存实测

Windows 11 x64 Release，隐藏窗口播放静音 WAV，启动后约 5 秒采样。下表为三个独立进程的中位数，单位 MiB。

| 音频长度 | v4 私有字节 | v5 私有字节 | v4 工作集 | v5 工作集 |
|---|---:|---:|---:|---:|
| 15 秒 | 9.09 | 3.39 | 26.77 | 19.23 |
| 180 秒 | 69.64 | 3.39 | 87.19 | 19.23 |

这次测试中，曲长增加 165 秒后，私有内存的中位数保持在 3.39 MiB。对照组为原生 v4。两组均跳过常规封面与歌词查询，尚无同机 Electron 进程树对照。详见[性能报告和复测命令](docs/performance-baseline.md)。

## 本地构建

在 Windows 11 x64 上准备 CMake 3.22+、MinGW-w64 和静态 zlib。首次配置会拉取并校验固定版本的 QuickJS-ng、dr_flac、TagLib 和 utf8cpp。离线构建及分发许可见[原生手册](native-desktop/README.md#构建)。

```powershell
cmake -S . -B build/native -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_REQUIRE_FIND_PACKAGE_ZLIB=ON -DZLIB_USE_STATIC_LIBS=ON
cmake --build build/native --parallel 4
ctest --test-dir build/native --no-tests=error --output-on-failure
.\build\native\lx-music-native-win64.exe --library .\build\native\demo.db
```

---

## 原版洛雪音乐桌面版 README

以下完整保留原版桌面工程的说明、许可和免责声明。下方的 Electron 构建方式、下载地址和平台列表适用于原版。

<p align="center"><a href="https://github.com/lyswhut/lx-music-desktop"><img width="200" src="https://github.com/lyswhut/lx-music-desktop/blob/master/doc/images/icon.png" alt="lx-music logo"></a></p>

<h1 align="center">LX Music 桌面版</h1>

<p align="center">
  <a href="https://github.com/lyswhut/lx-music-desktop/releases"><img src="https://img.shields.io/github/release/lyswhut/lx-music-desktop" alt="Release version"></a>
  <a href="https://github.com/lyswhut/lx-music-desktop/actions/workflows/release.yml"><img src="https://github.com/lyswhut/lx-music-desktop/workflows/Build/badge.svg" alt="Build status"></a>
  <a href="https://github.com/lyswhut/lx-music-desktop/actions/workflows/beta-pack.yml"><img src="https://github.com/lyswhut/lx-music-desktop/workflows/Build%20Beta/badge.svg" alt="Build status"></a>
  <a href="https://electronjs.org/releases/stable"><img src="https://img.shields.io/github/package-json/dependency-version/lyswhut/lx-music-desktop/dev/electron/master" alt="Electron version"></a>
  <!-- <a href="https://github.com/lyswhut/lx-music-desktop/releases"><img src="https://img.shields.io/github/downloads/lyswhut/lx-music-desktop/latest/total" alt="Downloads"></a> -->
  <a href="https://github.com/lyswhut/lx-music-desktop/tree/dev"><img src="https://img.shields.io/github/package-json/v/lyswhut/lx-music-desktop/dev" alt="Dev branch version"></a>
  <!-- <a href="https://github.com/lyswhut/lx-music-desktop/blob/master/LICENSE"><img src="https://img.shields.io/github/license/lyswhut/lx-music-desktop" alt="License"></a> -->
</p>

<!-- [![GitHub release][1]][2]
[![Build status][3]][4]
[![GitHub Releases Download][5]][6]
[![dev branch][7]][8]
[![GitHub license][9]][10] -->

<!-- [1]: https://img.shields.io/github/release/lyswhut/lx-music-desktop
[2]: https://github.com/lyswhut/lx-music-desktop/releases
[3]: https://ci.appveyor.com/api/projects/status/flrsqd5ymp8fnte5?svg=true
[4]: https://ci.appveyor.com/project/lyswhut/lx-music-desktop
[5]: https://img.shields.io/github/downloads/lyswhut/lx-music-desktop/latest/total
[5]: https://img.shields.io/github/downloads/lyswhut/lx-music-desktop/total
[6]: https://github.com/lyswhut/lx-music-desktop/releases
[7]: https://img.shields.io/github/package-json/v/lyswhut/lx-music-desktop/dev
[8]: https://github.com/lyswhut/lx-music-desktop/tree/dev
[9]: https://img.shields.io/github/license/lyswhut/lx-music-desktop
[10]: https://github.com/lyswhut/lx-music-desktop/blob/master/LICENSE -->

<p align="center">一个基于 Electron & Vue 开发的音乐软件</p>

## 说明

所用技术栈：

- Electron 30+
- Vue 3

已支持的平台：

- Linux
- macOS
- Windows 7 及以上

*移动版项目地址：https://github.com/lyswhut/lx-music-mobile*

> [!NOTE]
> 目前新项目 [Any Listen](https://github.com/any-listen/any-listen) 的桌面版、Web 版已实现 LX Music 的大部分功能，并额外支持 WebDAV 歌曲播放、WebDAV 数据同步、独立播放列表等功能。
> 我们以后的开发精力将主要集中在新项目上，之前大家在 LX Music 提的功能我们也会考虑在新项目中添加。
> 对于日常使用 LX Music 的人可以试试迁移到 Any Listen，若遇到任何问题可以发 issue 反馈。
>
> 关于我们开发新项目的原因，可以参考：[LX Music 项目发展调整与新项目计划](https://github.com/lyswhut/lx-music-desktop/issues/1912)。

软件变化请查看[更新日志](https://github.com/lyswhut/lx-music-desktop/blob/master/CHANGELOG.md)。

软件下载请查看 [GitHub Releases](https://github.com/lyswhut/lx-music-desktop/releases)。

使用常见问题请参阅[桌面版常见问题](https://lyswhut.github.io/lx-music-doc/desktop/faq)。

目前本项目的原始发布地址只有 [**GitHub**](https://github.com/lyswhut/lx-music-desktop/releases)，其他渠道均为第三方转载发布，与本项目无关！

为了提高使用门槛，本软件内的默认设置、UI 操作不以新手友好为目标，所以使用前建议先根据你的喜好浏览调整一遍软件设置，阅读一遍[音乐播放列表机制](https://lyswhut.github.io/lx-music-doc/desktop/faq/playlist)及[可用的鼠标、键盘快捷操作](https://lyswhut.github.io/lx-music-doc/desktop/faq/hotkey)。

### Scheme URL 支持

从 v1.17.0 起支持 Scheme URL，可以使用此功能在浏览器等场景下调用 LX Music，我们开发了一个[油猴脚本](https://github.com/lyswhut/lx-music-script#readme)配套使用。

脚本安装地址：[LX Music 辅助脚本](https://greasyfork.org/zh-CN/scripts/438148)。

若你想自己调用 LX Music，可以参考文档「[Scheme URL 支持](https://lyswhut.github.io/lx-music-doc/desktop/scheme-url)」部分。

### 数据同步服务

从 v2.2.0 起，我们发布了一个独立的[数据同步服务](https://github.com/lyswhut/lx-music-sync-server#readme)。如果你有服务器，可以将其部署到服务器上作为私人多端同步服务使用，详情看该项目说明。

### 开放 API 支持

从 v2.7.0 起支持开放 API 服务。启用该功能后，将会在本地启动一个 HTTP 服务，提供播放器相关的接口供第三方软件调用，详情看文档「[开放 API 服务](https://lyswhut.github.io/lx-music-doc/desktop/open-api)」部分。

### 数据存储目录

默认情况下，软件的数据存储在：

- Linux：`$XDG_CONFIG_HOME/lx-music-desktop` 或 `~/.config/lx-music-desktop`
- macOS：`~/Library/Application Support/lx-music-desktop`
- Windows：`%APPDATA%/lx-music-desktop`

在 Windows 平台上，若程序文件夹中存在 `portable` 文件夹，则自动使用此文件夹作为数据存储文件夹（适用于 v1.17.0 及以上版本）。

## 用户界面

<p><img width="100%" src="./doc/images/app.png" alt="lx-music desktop UI"></p>

## 贡献代码

本项目欢迎 PR，但为了 PR 能顺利合并，需要注意以下几点：

- 对于添加新功能的 PR，建议在提交 PR 前先创建 Issue 进行说明，以确认该功能是否确实需要。
- 对于修复 bug 的 PR，请提供修复前后的说明及重现方式。
- 对于其他类型的 PR，则适当附上说明。

贡献代码步骤：

1. 参照[源码使用方法](https://lyswhut.github.io/lx-music-doc/desktop/use-source-code)设置开发环境；
2. 克隆本仓库代码并切换至 `dev` 分支进行开发；
3. 提交 PR 至 `dev` 分支。

## 源码使用方法

请参阅：<https://lyswhut.github.io/lx-music-doc/desktop/use-source-code>

## 项目协议

本项目基于 [Apache License 2.0](https://github.com/lyswhut/lx-music-desktop/blob/master/LICENSE) 许可证发行，以下协议是对于 Apache License 2.0 的补充，如有冲突，以以下协议为准。

---

*词语约定：本协议中的“本项目”指 LX Music（洛雪音乐助手）桌面版项目；“使用者”指签署本协议的使用者；“官方音乐平台”指对本项目内置的包括酷我、酷狗、咪咕等音乐源的官方平台统称；“版权数据”指包括但不限于图像、音频、名字等在内的他人拥有所属版权的数据。*

### 一、数据来源

1.1 本项目的各官方平台在线数据来源原理是从其公开服务器中拉取数据（与未登录状态在官方平台 APP 获取的数据相同），经过对数据简单地筛选与合并后进行展示，因此本项目不对数据的合法性、准确性负责。

1.2 本项目本身没有获取某个音频数据的能力，本项目使用的在线音频数据来源来自软件设置内“自定义源”设置所选择的“源”返回的在线链接。例如播放某首歌，本项目所做的只是将希望播放的歌曲名、艺术家等信息传递给“源”，若“源”返回了一个链接，则本项目将认为这就是该歌曲的音频数据而进行使用，至于这是不是正确的音频数据本项目无法校验其准确性，所以使用本项目的过程中可能会出现希望播放的音频与实际播放的音频不对应或者无法播放的问题。

1.3 本项目的非官方平台数据（例如“我的列表”内列表）来自使用者本地系统或者使用者连接的同步服务，本项目不对这些数据的合法性、准确性负责。

### 二、版权数据

2.1 使用本项目的过程中可能会产生版权数据。对于这些版权数据，本项目不拥有它们的所有权。为了避免侵权，使用者务必在 **24 小时内** 清除使用本项目的过程中所产生的版权数据。

### 三、音乐平台别名

3.1 本项目内的官方音乐平台别名为本项目内对官方音乐平台的一个称呼，不包含恶意。如果官方音乐平台觉得不妥，可联系本项目更改或移除。

### 四、资源使用

4.1 本项目内使用的部分包括但不限于字体、图片等资源来源于互联网。如果出现侵权可联系本项目移除。

### 五、免责声明

5.1 由于使用本项目产生的包括由于本协议或由于使用或无法使用本项目而引起的任何性质的任何直接、间接、特殊、偶然或结果性损害（包括但不限于因商誉损失、停工、计算机故障或故障引起的损害赔偿，或任何及所有其他商业损害或损失）由使用者负责。

### 六、使用限制

6.1 本项目完全免费，且开源发布于 GitHub 面向全世界人用作对技术的学习交流。本项目不对项目内的技术可能存在违反当地法律法规的行为作保证。

6.2 **禁止在违反当地法律法规的情况下使用本项目。** 对于使用者在明知或不知当地法律法规不允许的情况下使用本项目所造成的任何违法违规行为由使用者承担，本项目不承担由此造成的任何直接、间接、特殊、偶然或结果性责任。

### 七、版权保护

7.1 音乐平台不易，请尊重版权，支持正版。

### 八、非商业性质

8.1 本项目仅用于对技术可行性的探索及研究，不接受任何商业（包括但不限于广告等）合作及捐赠。

### 九、接受协议

9.1 若你使用了本项目，即代表你接受本协议。

---

若对此有疑问请 mail to: lyswhut+qq.com (请将 `+` 替换为 `@`)
