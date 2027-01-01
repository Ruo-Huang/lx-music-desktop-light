# 原生播放器验收记录

## 2027-01-02 · 原生 v5.5 图标和软件背景

Windows x64 本地 Release，代码提交 `6c1cc327`。用独立内存库和程序生成的图片验证，没有导入个人图片或修改用户库。示例见[背景设置和播放详情](../native-desktop/README.md#软件背景)。

| 检查项 | 本地结果 |
|---|---|
| 图标和缩放 | 可读取 Light 资源和窗口小图标。检查最大字号及黑色背景下的侧栏、音源标签和底栏时间。 |
| 图片导入 | 2400 × 1400 的 JPG、BMP、PNG 均成功缩放并保存，回读数据库选项可恢复图片。中文文件名可用。取消替换、导入损坏文件均保留旧背景，恢复默认后清除副本。 |
| 页面绘制 | 设置页点击 30% 后重读偏好一致。列表滚动前后同坐标的背景像素一致。黑色图片在 40% 时采样符合预期。检查歌单、设置和详情页截图。 |
| 资源复测 | `lx-window-check.exe --stress` 启用背景，用本地静音 WAV 预热 12 次再切歌 100 次，每次 40 轮暂停切换与定位。每 20 次取样，GDI 对象保持 42，进程句柄为 456 → 457 → 457 → 458 → 461 → 456。 |
| 播放回归 | 6 组 CTest 各重复 5 次均通过。用 dist 目录 WAV、MP3、FLAC 验证播放、暂停、定位及结尾，本机回环流测试通过。 |

复测时先按[窗口测试说明](../native-desktop/README.md#界面与本地验证)构建测试程序，再在构建目录执行 `./lx-window-check.exe --stress`。自动测试直接调用选择文件后的导入逻辑，未操作系统文件选择框或真实托盘菜单。此次未重跑 v5.4 的 65 分钟双窗口内存长测。

## 2027-01-02 · 原生 v5.4 实播、自动换源与双窗口长测

[实播报告和资源曲线](native-soak-v5.4.md)记录了测试口径、前后对照、峰值、复测命令和未覆盖项。1,234 个可读文件都观察到播放时钟前进，1 条失效路径自动跳过。实际音源用非音乐正弦信号验证在线接替，另外使用本机 WAV 和三个原始脚本复现两次失败后接替播放。

## 2027-01-01 · 原生 v5.3 桌面歌词、播放详情与音源优先级

Windows x64、MinGW、CMake Release，代码版本 `e92efef8`。使用临时曲库、模拟脚本和本机回环静音流。操作方法与效果图见[播放详情](../native-desktop/README.md#播放详情)、[桌面歌词](../native-desktop/README.md#桌面歌词)及[音源优先级](../native-desktop/README.md#音源优先级)。

| 检查项 | 结果 |
|---|---|
| 离线回归 | 6 组各重复 5 次，30 次均通过。包括字号与不透明度边界、颜色持久化、音源顺序、停用与移除。另以零音量验证 WAV、MP3、FLAC 的暂停、定位和结尾。 |
| 桌面歌词及详情 | 屏幕外窗口测试通过。检查分层窗口不透明度、工具栏调节、置顶、锁定穿透、关闭，详情页检查冻结与恢复、滚轮、对齐、拖动跳转、全文与单行复制内容。检查向指定歌单添加歌曲和去重。核对正常及窄窗口截图。 |
| 换源 | 3 个模拟脚本按指定顺序报错，关闭自动换源只尝试首选。取消请求后不再重试。手动换源可在等待自动切歌时重新开始。本机 HTTP 404 触发 Windows 流播放错误后继续尝试剩余脚本。单独以 HTTP 206 静音流验证播放、暂停、恢复及结束。 |
| 快速切歌 | 预热后连续 100 次重开、暂停与定位。进程句柄起始 455，每 20 次采样为 458、459、460、456、457。GDI 对象各次均为 28。短测未见持续增长，未验证 24 小时运行。 |

使用下列命令复测。窗口检查需要 Windows 桌面和音频输出设备，会在当前目录生成测试截图。测试脚本使用本机临时端口。

```powershell
cmake --build build/v5 --parallel 6 --target all lx-window-check
ctest --test-dir build/v5 --repeat until-fail:5 --output-on-failure --timeout 20
./build/v5/lx-settings-tests.exe dist/test.wav dist/test.mp3 dist/test.flac
python native-desktop/tests/check_stream.py ./build/v5/lx-online-tests.exe
Push-Location build/v5
python ../../native-desktop/tests/check_stream.py ./lx-window-check.exe
./lx-window-check.exe --stress
Pop-Location
```

未使用外部音源拉取歌曲，未验证第三方服务成功接替。未改写系统剪贴板。系统取色器、排序弹窗的人工操作和跨屏缩放仍待实机复核。

## 2027-01-01 · 原生 v5.2 播放日志

本地 Windows Release 构建通过 6 组离线测试，每组重复 5 次。新增测试覆盖默认关闭、中文目录持久化、恢复默认、独立开关、按顺序追加、标题换行处理、切换目录、设备恢复计时以及目录不可写。使用本地 WAV、MP3 和 FLAC 做零音量回归，验证暂停和拖动不增加累计时长。回环 HTTP 静音流验证暂停、恢复、跳转及播放结束的计时。

屏幕外窗口测试验证了点击两个日志开关、自动播放后提前停止及日志写入。两个开关同时开启，预热 12 次后进行 100 次快速重开和暂停定位压力测试。实际产生的历史与时长条数一致。进程句柄从 455 到 456，GDI 对象维持 28。测试未覆盖失联网络盘或异常断电。详细操作见[播放日志](../native-desktop/README.md#播放日志)。

上一版详见 [v5.1 稳定性复现与压力测试](native-stability.md)。

## 2026-12-31 · 原生 v5

Windows 11 x64、MinGW 13.2、CMake Release，使用本地依赖源码。下列检查使用测试目录、内存库和临时音频副本。打包范围排除了测试库、曲目、下载内容、脚本与个人路径。

| 原编号 | 本轮实测 | 仍需验证 |
|---|---|---|
| 01、10、12 | 6/6 CTest 连续三轮通过，包括原有布局、歌单、在线模拟和新增设置测试。窗口测试覆盖设置导航、点击持久化、暂停、定时、拖词跳转、记忆恢复、自动播放、出错跳过以及音量和静音。 | 多屏缩放、系统快捷键实际冲突、读屏交互。 |
| 02–04 | 只读检查样例库和转换库完整性。1,235 条 LXMC 对照 8 个字段一致。原生导出再导入的歌曲 ID 和路径顺序一致。 | 不代表所有路径仍可播放。 |
| 05、06 | 本地 Release 未签名，已核对压缩包完整性和随包 EXE 的 SHA-256。 | 未推送或触发云端构建。 |
| 07、08 | 提供的 WAV、MP3 和 FLAC 在应用内零增益输出下通过暂停、四次定位、恢复和曲尾检查。FLAC 单独跳到末尾前半秒，解码恰好半秒帧数。回环 HTTP 的静音流通过。 | 未评价实曲听感，实际多声道输出及拔插设备未验证。 |
| 13–15 | 核对本地 LRC 偏移、多时间戳、LX 扩展、翻译与罗马音换序、繁体、逐字计时和 UTF-8 / GBK。三个音频样本的副本均可写入和读回歌词标签。 | 真实托盘、任务栏、窗口置顶和全屏覆盖场景需人工确认。 |
| 16–18 | 两个本地测试音源通过离线初始化，三个脚本通过模拟取址。队列并发上限、取消、换源、同名跳过、文件命名、歌词标签和同名文件另存均有离线检查。 | 未用外部服务获取音乐。真实音源授权、命中率、限流和完整联网下载未实测。 |
| 20 | 三轮隐藏窗口测量结果和 EXE 标识见[性能报告](performance-baseline.md)。 | 尚无同机 Electron 进程树、前台播放和长时对照。 |

复测命令在仓库根目录执行。最后三项使用本机测试素材，`roundtrip.lxmc` 需要指定一个尚未存在的输出文件。

```powershell
ctest --test-dir build/native --no-tests=error --output-on-failure
cmake --build build/native --target lx-window-check --parallel 4
Push-Location build/native
.\lx-window-check.exe
Pop-Location
python native-desktop/tests/check_stream.py .\build\native\lx-online-tests.exe
python dist/handover-2c26b028/verify.py
.\build\native\lx-playlist-tests.exe dist/lx_list_part_local.lxmc dist/lxmc_import_test.db build/native/roundtrip.lxmc
.\build\native\lx-settings-tests.exe dist/test.wav dist/test.mp3 dist/test.flac
```

## 历史验收 · UI v4

2026-12-30 · Windows 11 x64 · UI v4 `37900ae4`。沿用 `2c26b028` 交接表中的 20 个编号。本地原表和旧包说明保留当时状态，后续复测在此追加。**已验收**表示用户确认对应流程，**通过**仅指所列检查，**部分**表示仍有未覆盖场景。

## 用户验收与本地回归

- 歌单编辑、排序、去重、导出与五种播放模式已获用户验收。在线版本 `0add317b` 的搜索、在线播放及下载由用户实测通过。UI v4 已获用户认可并授权推送。
- 本轮使用独立目录 `build/ui-v4-check`，MinGW 13.2、CMake Release、静态 zlib 和本地 QuickJS-ng 0.11.0 源码。5 项 CTest、Win32 窗口测试、回环静音流与本地脚本离线初始化均通过。复建命令见[原生手册](../native-desktop/README.md)。
- v4 开发期联网核对过网易云公开歌单。一次查询返回 30 个结果，选中标称 1,767 首的歌单，前两页各返回 30 条。网络封面查询和解码成功。LRCLIB 使用空匹配词得到 HTTP 200，歌词命中率未知。
- v3 诊断记录中，一份本地音源的测试信号取址返回 404，另一份曾收到 429，随后通过 60 Hz 静音播放及地址缓存重播。v4 未重新验证这两份脚本的真实服务。离线初始化只证明脚本能在当前接口下启动。

## 交接表续记

| 编号 | 模块 | 状态 | 依据和下次检查 |
|---:|---|---|---|
| 01 | 核心测试 | 通过 | 5/5。Release 核心测试编译参数中 `-UNDEBUG` 位于 `-DNDEBUG` 之后，断言启用。 |
| 02 | 旧库 | 通过 | 交接脚本只读检查结构样例及转换库，两个 `integrity_check` 均为 ok。 |
| 03 | LXMC | 通过 | 1,235 条的歌单 ID、位置、歌曲 ID、标题、歌手、专辑、时长、路径逐行一致。另做原生导出再导入，条数、ID 和路径顺序一致。未检查全部音频是否仍在磁盘。 |
| 04 | WAV | 通过 | 头信息为 44.1 kHz 双声道 16 位、10,337,040 帧、234.4 秒。音质另验。 |
| 05 | 签名 | 待复核 | 本地 v4 EXE 状态为 NotSigned，随包哈希一致。历史隔离记录缺同一文件的哈希，不能推断两者关系。 |
| 06 | 云端 | 逐次核验 | 旧在线版本两项构建成功。新提交按下方步骤核对远端、原生构建和随包哈希。 |
| 07 | 格式 | 部分 | 新版静音 PCM WAV 通过。WAV、MP3、FLAC 的实曲听感、切换和变速仍需逐项回归。 |
| 08 | 队列 | 部分 | 5 种模式顺序测试、静音流暂停恢复及自然结束通过。待复测连续拖动、手动切歌、自动续播。 |
| 09 | 筛选 | 待回归 | 播放时筛到一首，再刷新歌词、清空筛选，检查当前项和播放队列。 |
| 10 | 多歌单 | 通过 | 多列表隔离、复制、调序、重新打开数据库恢复选择通过。 |
| 11 | 本地导入 | 部分 | 中文路径和重复文件测试通过。补测真实目录递归扫描及重复导入后的播放。 |
| 12 | 界面 | 已验收 | 1,440 组布局检查、四页切换、五模式与中文提示、音量滑条通过。仍需多屏 100%、150%、200% 实机跨屏检查。 |
| 13 | 系统 | 待回归 | 托盘菜单、系统媒体键冲突、退出后无残留。窗口测试不注册托盘与媒体键。 |
| 14 | 任务栏 | 待回归 | 实机核对缩略图三个按钮、播放进度和暂停状态。 |
| 15 | 本地歌词 | 部分 | 测试 LRC 多时间戳与偏移、真实 WASAPI 静音播放、底栏同步及本地封面通过。待测拖动后精确跳转。 |
| 16 | 在线匹配 | 部分 | 接口连通已核对。按同名异歌手、不同版本和纯音乐记录正确数与样本总数。 |
| 17 | 缓存 | 待回归 | 分别测试未过期、手动刷新、30 天过期和断网，核对失败后的显示与旧缓存。 |
| 18 | 清理 | 待回归 | 在隔离环境核对清理只影响应用歌词缓存，保留本地音频和同名 LRC。 |
| 19 | 兼容 | 部分 | 原生歌单副本、LXMC 和转换库通过。整库收藏、设置、下载历史及回滚演练待做。 |
| 20 | 性能 | 部分 | 已有三轮[原生内存基线](performance-baseline.md)。缺同机 Electron 进程树和长时对照。 |

## 核对云端构建

1. 在仓库根目录执行 `git rev-parse HEAD` 和 `git ls-remote origin refs/heads/master`。核对推送时的提交，后续分支前移时以对应的历史提交为准。
2. 打开 [native-windows-build](https://github.com/Ruo-Huang/lx-music-desktop-light/actions/workflows/native-build.yml)，按提交号找到成功运行。下载对应的 `lx-music-native-windows-<完整提交号>`，在空目录中解压。此工作流运行原生 CTest，桌面窗口测试、联网测试和性能采样另行执行。
3. 在产物解压目录中运行以下 PowerShell 命令。比较同一构建随附的哈希，另外记录签名状态。

```powershell
$expected = (Get-Content -LiteralPath '.\SHA256SUM.txt' -Raw -ErrorAction Stop).Trim()
$exe = '.\lx-music-native-win64.exe'
$actual = (Get-FileHash -LiteralPath $exe -Algorithm SHA256 -ErrorAction Stop).Hash
if ($actual -ne $expected) { throw '程序与随包哈希不一致' }
$actual
Get-AuthenticodeSignature -LiteralPath $exe | Select-Object Status
```

## 继续记录

每轮追加「日期、提交、环境、编号、步骤、期望、实测、证据、剩余问题」。原始交接资料位于本地 `dist/handover-2c26b028`。若保留该目录及配套样本，可从仓库根目录执行 `python dist/handover-2c26b028/verify.py` 复核 02–04。没有私人样本时按[样例库说明](sqlite-test.md)和[歌单测试](lxmc-sqlite-test.md)运行合成用例。

[返回改进记录和下一步](native-roadmap.md)
