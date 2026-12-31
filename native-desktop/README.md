# LX Music 轻量版 · Windows 原生手册

当前为原生 v5.2。使用 Windows 11 x64 原生程序时，开发和运行均无需安装 Electron、Chromium 或 Node.js。原版源码保留供兼容性核对。下文命令从仓库根目录执行。

[改进记录与下一步](../docs/native-roadmap.md) · [验收表](../docs/native-validation.md) · [功能矩阵](../docs/feature-matrix.md) · [内存基线](../docs/performance-baseline.md) · [数据兼容](../docs/database-compatibility.md)

## 首次使用

1. 从 [Windows 构建记录](https://github.com/Ruo-Huang/lx-music-desktop-light/actions/workflows/native-build.yml) 选择对应提交的成功运行，下载并解压 `lx-music-native-windows-<提交号>`。对照随包的 `SHA256SUM.txt` 核对 EXE。校验命令见[验收记录](../docs/native-validation.md)。
2. 完全退出其他原生实例。直接启动 `lx-music-native-win64.exe` 沿用默认原生库。需要独立体验时，在可写目录使用 `--library` 指定新的测试库。旧版测试包里的独立数据库不会自动合并。
3. 在「我的列表」添加本地文件或导入备份。在线搜索可直接使用，在线取址和下载需要自行选择有权使用的音源。联网封面和歌词默认开启，可在播放前到「设置」分别关闭。

![UI v4 的列表和播放模式浮层，使用测试数据](../docs/images/native-ui-v4.png)

## 目录

- `src/core` 播放模式、排序、同名歌曲分组和事件总线
- `src/storage` 原生 SQLite 歌单库、洛雪歌单导入与导出
- `src/audio` 本地 WASAPI 输出与 Media Foundation 在线流播放
- `src/online` 平台目录查询、QuickJS 音源接口和 WinHTTP 下载
- `src/platform/windows` Win32 主窗口
- `tests` 核心、歌单、导出、播放模式、在线音乐和布局测试

## 构建

在 Windows 11 x64 上使用 CMake 3.22+、MinGW-w64 C/C++20 和 zlib。以下配置要求支持压缩的 LXMC 歌单。若使用自定义工具链，可用 `-DZLIB_ROOT=...` 指定安装目录。

首次配置由 CMake 下载下表中的源码并核对固定的 SHA-256。可以先把对应版本解压到本地，再将表中四个参数同时附加到配置命令，完成离线构建。版本和哈希见 [CMakeLists.txt](../CMakeLists.txt)。

| 依赖 | 本地参数示例 | 分发时附带 |
|---|---|---|
| QuickJS-ng 0.11.0 | `-DFETCHCONTENT_SOURCE_DIR_LX_QUICKJS=D:/deps/quickjs-0.11.0` | `QuickJS-LICENSE.txt` |
| [dr_flac 0.13.4](https://github.com/mackron/dr_libs/tree/flac-0.13.4) | `-DFETCHCONTENT_SOURCE_DIR_LX_DRFLAC=D:/deps/dr_libs-flac-0.13.4` | `dr_flac-LICENSE.txt` |
| [TagLib 2.1.1](https://github.com/taglib/taglib/tree/v2.1.1) | `-DFETCHCONTENT_SOURCE_DIR_LX_TAGLIB=D:/deps/taglib-2.1.1` | `TagLib-MPL.txt` |
| [utf8cpp 4.0.6](https://github.com/nemtrif/utfcpp/tree/v4.0.6) | `-DFETCHCONTENT_SOURCE_DIR_LX_UTFCPP=D:/deps/utfcpp-4.0.6` | `utf8cpp-LICENSE.txt` |

```powershell
cmake -S . -B build/native -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_REQUIRE_FIND_PACKAGE_ZLIB=ON -DZLIB_USE_STATIC_LIBS=ON
cmake --build build/native --parallel
ctest --test-dir build/native --no-tests=error --output-on-failure
.\build\native\lx-music-native-win64.exe
```

GitHub Actions 会在 Windows Runner 上生成 `lx-music-native-win64.exe` 和 `SHA256SUM.txt`，下载后应先校验 SHA-256。

## 界面与本地验证

左栏从上到下依次是「在线搜索与在线歌单」「我的列表」「我的下载」和「设置」。图标悬停显示中文名称。「我的列表」的副栏用于切换歌单。双击歌曲或点击耳机图标即可播放，行尾的加号可加入已有歌单或新建歌单。窗口较窄时会收起专辑列和来源标记。底栏常驻，切换页面保留播放队列。

需要复查窗口绘制和交互时，可在 Windows 桌面会话中执行以下命令。测试会在构建目录创建测试窗口截图、静音 WAV、本地封面与 LRC，使用独立的内存库和系统音频设备。

```powershell
cmake --build build/native --target lx-window-check --parallel 4
Push-Location build/native
.\lx-window-check.exe
Pop-Location
```

另有两项需要联网的独立测试。`lx-online-tests.exe --lists` 读取公开歌单和两页曲目元数据，`lx-window-check.exe --cover` 查询并解码一张专辑封面。

## 歌单管理

直接启动使用 `%LOCALAPPDATA%\LX Music Native\playlists.db`。左侧可新建和导入歌单，重启时恢复上次选择。支持从原版洛雪 v2 的 LXMC、JSON、原生库及项目转换工具生成的 SQLite 库导入副本。重名时自动加序号。

- 用「添加歌曲」或「文件夹」导入本地音频。右键歌曲可复制到其他歌单。移除歌曲和删除歌单均不删除音频文件。
- 「导出」可保存当前歌单（`playListPart_v2`）或全部歌单（`playList_v2`）。在原版中分别使用单歌单导入和设置中的歌单恢复。备份只包含歌曲信息，分享前注意其中的本地文件路径。旧原生库中缺少来源信息的在线歌曲需要从原始 LXMC 重新导入。
- 「排序」按歌曲名、专辑、艺术家、时长、来源进行正序或倒序排列，也可随机重排。操作保存到整张歌单。新加歌曲会读取 Windows 文件标签，旧歌单可以在排序菜单中补读缺失的歌手、专辑和时长。
- 「更多操作 → 歌曲去重」按歌名分组，忽略首尾空白和英文字母大小写。对照歌手、专辑、来源和文件路径后勾选要移出的记录。默认不选择任何歌曲。

## 设置与播放

![基本设置和分类导航](../docs/images/native-settings-v5.png)

偏好按原生库保存。设置页左列切换六个分组，右侧可以滚动。进入设置后仍可用底栏控制播放。

- **基本设置** 可调窗口、字号、字体和底栏浮层动画。F11 切换全屏，Esc 可退出。开启关闭到托盘后，左键托盘图标还原窗口，右键菜单可退出。定时暂停按本次运行倒计时，支持取消。
- **播放设置** 分别控制自动播放和记住进度。只开启记忆时，下次启动点击播放即可续听。播放进度每 5 秒及退出时保存到秒。来自在线搜索的曲目只恢复最后一首的元数据，并重新取址。播放失败后默认等待约 1.2 秒跳过，可点取消。遇到重复失败的歌曲或连续失败达到 32 首时停止。禁用切歌模式保留停止行为。
- **播放详情页** 点底栏封面或歌曲信息展开，点「收起歌词」或按 Esc 返回。开启拖动后，上下拖动选择目标行，松开跳转。翻译、罗马音、逐字播放依赖歌词内容，缺少逐字数据时按行显示。
- **桌面歌词** 点「词」切换。未锁定时可拖动，锁定后鼠标穿透。支持置顶、限制主屏、全屏隐藏、透明度、换行、缩放和三种加粗选项。歌词进度独立显示在歌词窗口的任务栏按钮上。
- **下载设置** 初次下载选择目录，后续可更改。并发数为 1–6，默认 2。可按来源列表建子目录、调整命名、跳过同名文件，或自动添加序号。勾选换源后，失败时会尝试其他已导入的脚本，默认关闭。请只保留可信脚本。
- **快捷键设置** 点击按键框再按组合键，Delete 清除，Esc 取消。软件内默认 F5 播放或暂停、F2 搜索、Alt + ↓ 最小化。全局快捷键与媒体键可整体停用，注册失败会标注冲突。收藏会添加到「我喜欢」，不喜欢会让自动续播跳过该曲，重新收藏即可取消。

### 播放模式与媒体信息

将鼠标移到底栏的模式图标上方，选择五个图标之一。悬停查看中文说明，也可以点击当前模式打开文字菜单。音量图标悬停展开滑条，音量和模式保存在当前库。列表循环在曲尾回到第一首，列表随机按轮次播放且不改动歌单，顺序播放在最后一首后停止，单曲循环重复当前歌曲，禁用歌曲切换在当前歌曲结束后停止。所有模式均可手动上下首。

底栏左侧显示封面、歌曲名、歌手和当前歌词。点击「词」切换桌面歌词。封面优先使用 Windows 提供的音频缩略图、同名 JPG/PNG 及目录中的 cover.jpg、cover.png、folder.jpg。歌词按同名 UTF-8 或 GBK LRC、内嵌歌词、30 天内缓存的顺序查找。可识别 LX 的 `[awlrc:...]` 扩展和 `<起点毫秒,时长毫秒>` 逐字标记。

「设置」内的封面和歌词联网开关默认开启，分别控制两类后台查询。缺少本地信息时，会使用歌曲名、歌手或平台曲目编号查询网易云音乐、Apple 及其封面服务，向支持 `lyric` 的当前在线音源或 LRCLIB 查询同步歌词。关闭后仍可使用本地文件和已有歌词缓存。右键托盘图标可以清理歌词缓存。

## 在线音乐

1. 在「在线搜索」输入歌名或歌手后按回车。「综合」按各平台的结果顺序交替展示网易云、酷狗和酷我，保留同名的不同版本。可切换到单个平台重新查询，也可翻页。QQ 音乐与咪咕分别有返回 2001 和 411 的历史记录，实际可用性取决于平台。
2. 选中歌曲后点击「加入歌单」，或在右键菜单选择目标歌单。搜索和收藏无需导入音源。歌单保存平台、歌曲 ID 和原版 LX v2 所需的元数据。同一平台的同一条目只添加一次。
3. 在「音源设置」导入可信的 LX `.js` 脚本，确认后离线检查初始化。可保存多个脚本、选择当前脚本、停用或移除。脚本以明文副本保存在当前库内，导出 LXMC 或 JSON 歌单时不包含脚本。不要分享含有私密配置的数据库。
4. 双击在线歌曲，播放器会请求当前音源的 `musicUrl`，再将地址交给 Windows 异步播放。从搜索结果开始播放时，当前页成为播放队列，翻页或切换平台不会改变正在播放的队列。播放和下载音质可在「音源设置」中选择。
5. 在「在线歌单」搜索网易云公开歌单，双击进入曲目页。可翻页、逐首播放或加入本地歌单。公开范围和可见曲目由平台决定。
6. 选中有权下载的在线歌曲后点击「加入下载队列」，或在歌单中右键选择「通过音源下载」。可连续添加，队列最多 100 个任务，单个音频上限 512 MiB。在「我的下载」取消全部任务，或定位、播放成功记录。移除记录会保留文件。队列不跨重启保存。
7. 封面和歌词可嵌入支持相应标签的音频格式。还可另存 UTF-8 或 GBK 的同名 LRC，已有歌词文件会保留。嵌入和另存分别可选翻译、罗马音和 LX 扩展。LX 扩展按原版格式打包完整的可用歌词轨道。扩展以外的翻译和罗马音开关控制普通播放器可读的文本。联网开关也适用于下载时的封面和歌词查询。

播放失败时，点击底部的「播放失败」查看歌曲、平台、脚本文件和失败原因。在「音源设置 → 选择音源并重试播放」可以手动指定另一个已导入的可信脚本。播放不会自动改用其他脚本，下载换源由下载设置单独控制。若平台返回 `1405 非法appId参数`，说明应用标识未获接受，请检查音源的接入配置或切换至已获授权的音源。更换音质无法解决应用标识错误。

音源接口参照原版 `src/main/modules/userApi/renderer/preload.js`、`src/common/utils/tools.ts` 和 `src/renderer/core/music/utils.ts`。使用桌面脚本接口版本 `2.0.0`，将歌单 v2 的 `meta` 转换为脚本所需的 `musicInfo`。自动音质在歌曲和音源均声明支持 320k 时优先使用 320k，否则优先选 128k。手动选择的音质不自动替换。

脚本在进程内运行，支持 LX 初始化、请求事件、HTTP、部分 buffer 和 MD5 接口。未提供 Node、文件系统或系统命令接口。脚本可以向外部服务发送请求，离线初始化成功不保证服务可用或脚本可信。只导入已审查且有权使用的脚本。平台目录、音源授权、音频编码及服务器对流式播放的支持都会影响结果。

原版在 `src/main/modules/userApi/rendererEvent/rendererEvent.ts` 中加载和复用音源，在 `src/renderer/core/music/online.ts` 中优先查询播放地址缓存。原生版在首次播放或下载时创建当前音源的 QuickJS 会话，切歌时复用，切换、停用或重新导入脚本时释放。最多缓存 8 条临时地址，每条 5 分钟，仅保存在内存中。播放失败或链接时长与目录相差超过 5 秒且超过 20% 时会清空缓存。时长不符会在底栏提示。

同一主机的请求排队执行，合并并发的相同 GET，遵守服务的 `Retry-After`。播放取址收到 HTTP 429 时保留会话，显示 60 秒倒计时，之后最多再尝试一次。点击播放区的取消图标或切歌可中断。下载不在同一脚本上自动重试。HTTP 404 表示该请求的远端资源未找到，可在音源设置中手动换源。

## 播放日志

在「设置 → 基本设置」向下滚动到「播放日志目录」。点「更改」选择文件夹，点「恢复默认」返回 Windows 临时目录。可在资源管理器地址栏输入 `%TEMP%` 打开默认目录。临时文件可能被系统清理，长期保留时请选自己的文件夹。更改目录不会移动旧文件。

![播放日志目录和两个独立开关](../docs/images/native-log-settings.png)

两个开关随当前原生库保存，默认均关闭。日志保存在本地，采用 UTF-8，每条一行，字段以制表符分隔。

| 开关 | 文件 | 记录内容 |
|---|---|---|
| 记录播放历史 | `lx-music-history.log` | 按播放顺序追加本地时间和歌名。检测到播放进度后即记录一次，提前切歌也保留。暂停后继续不会重复，重新播放会再记一条。 |
| 记录实际播放时长 | `lx-music-duration.log` | 每次播放结束、切歌、停止或正常退出时追加结算时间和实际时长，格式为时、分、秒和毫秒。历史开关同时开启才会附上歌名。 |

本地播放按 WASAPI 消耗的音频帧计时，在线播放依据媒体时钟估算。暂停、拖动进度条跳过的部分和恢复播放时的起始位置不计入时长。播放中更改日志目录或开关时，已累计部分按原设置结算，之后按新设置记录。只打开歌单、加载失败或尚未开始播放时不记历史。关闭窗口到托盘后仍会继续记录正在播放的歌曲。

日志由后台线程按顺序追加，最多排队 256 条。目录不可写或队列满时，基本设置会显示警告，失败的记录不会改写到其他目录。强制结束进程可能丢失尚未写入的记录。默认目录下的不同原生库共用文件名，需要隔离时请分别选择目录。

## 隔离验证

本地音频按块转换为浮点帧并由 WASAPI 共享模式输出。最大声道选项使用设备混音配置的声道数，下首本地歌曲生效。在线流由 Windows 管理输出。测试模式会把诊断写入 `%TEMP%\lx-music-native-test.log`。

```powershell
.\build\native\lx-music-native-win64.exe --test-audio C:\Music\demo.wav
```
程序为单实例，各次验证之间先退出上一个窗口。`--test-db` 将文件导入内存预览，退出后不保留修改。`--library` 指定可持久化的原生测试库，请与已有的外部数据库分开。

```powershell
.\build\native\lx-music-native-win64.exe --test-db .\dist\lx_list_part_local.lxmc
.\build\native\lx-music-native-win64.exe --library .\build\native\demo.db
```

CTest 默认离线运行。下列命令按需运行。前两条需要自行提供对应的本地测试脚本，分别验证离线初始化和模拟取址。后两条通过本机 HTTP 服务播放两秒静音，以及联网搜索「钢琴」并将结果保存到内存库。静音测试需要 Python 3 和可用的音频输出设备。目录测试仅查询歌曲信息，不加载第三方脚本，不下载音乐。

```powershell
.\build\native\lx-online-tests.exe --offline-inspect .\dist\test_source.js .\dist\test_source1.js
.\build\native\lx-online-tests.exe --offline-resolve .\dist\test_source.js .\dist\test_source1.js .\dist\lx-music-source.js
python native-desktop/tests/check_stream.py .\build\native\lx-online-tests.exe
.\build\native\lx-online-tests.exe --catalog
```

`--offline-resolve` 针对上述本地样例模拟 HTTP 成功和失败响应，验证脚本调用与报错。该模式不访问任何音源服务，不验证令牌、平台权限或真实链接有效期。

### 真实联网诊断

以下独立工具不会随常规构建或 CTest 自动执行。它读取本地 `dist` 中的指定脚本。脚本、真实歌单和测试音频均不随 Git 克隆分发。请在仓库根目录运行，仅对已审查的脚本执行联网验证。脚本会向各自服务发送请求。工具不打印完整播放链接或令牌，不保存媒体，不改变系统音量。

```powershell
cmake --build build/native --target lx-source-probe
.\build\native\lx-source-probe.exe --preview
.\build\native\lx-source-probe.exe --flower-tx
.\build\native\lx-source-probe.exe --star-delayed-check
```

- `--preview` 在禁网回调中列出脚本的初始请求目标。
- `--flower-tx` 用 `test_source.js` 请求 QQ 音乐目录中的 1000 Hz 测试信号。
- `--star-delayed-check` 用 `test_source1.js` 请求酷狗目录中的 60 Hz 正弦信号。先核对文件大小，再检查解码后 2 秒内的信号能量，目标频率占比超过 80% 才静音播放到自然结束，并从内存缓存重播。若服务持续拒绝、目录条目变化或信号不符，工具返回非零退出码。
