# Native Desktop

这是 LX Music 的 C++20 Windows 11 原生桌面重构目录。原 Electron 工程仍位于仓库原有目录，两个版本并行维护以保证兼容迁移。

## 目录

- `src/core` 播放模式、排序、同名歌曲分组和事件总线
- `src/storage` 原生 SQLite 歌单库、洛雪歌单导入与导出
- `src/audio` 音频引擎与 WASAPI 输出
- `src/platform/windows` Win32 主窗口
- `tests` 核心、歌单、导出、播放模式和布局测试

## 构建

在 Windows 11 x64 上使用 CMake 3.22+、MinGW-w64 C++20 和 zlib。以下配置要求支持压缩的 LXMC 歌单。若使用自定义工具链，可用 `-DZLIB_ROOT=...` 指定安装目录。

```powershell
cmake -S . -B build/native -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_REQUIRE_FIND_PACKAGE_ZLIB=ON -DZLIB_USE_STATIC_LIBS=ON
cmake --build build/native --parallel
ctest --test-dir build/native --no-tests=error --output-on-failure
.\build\native\lx-music-native-win64.exe
```

GitHub Actions 会在 Windows Runner 上生成 `lx-music-native-win64.exe` 和 `SHA256SUM.txt`，下载后应先校验 SHA-256。

## 歌单管理

直接启动使用 `%LOCALAPPDATA%\LX Music Native\playlists.db`。左侧可新建和导入歌单，重启时恢复上次选择。支持从原版洛雪 v2 的 LXMC、JSON、原生库及项目转换工具生成的 SQLite 库导入副本。重名时自动加序号。

- 用「添加歌曲」或「文件夹」导入本地音频。右键歌曲可复制到其他歌单。移除歌曲和删除歌单均不删除音频文件。
- 「导出」可保存当前歌单（`playListPart_v2`）或全部歌单（`playList_v2`）。在原版中分别使用单歌单导入和设置中的歌单恢复。备份只包含歌曲信息，分享前注意其中的本地文件路径。旧原生库中缺少来源信息的在线歌曲需要从原始 LXMC 重新导入。
- 「排序」按歌曲名、专辑、艺术家、时长、来源进行正序或倒序排列，也可随机重排。操作保存到整张歌单。新加歌曲会读取 Windows 文件标签，旧歌单可以在排序菜单中补读缺失的歌手、专辑和时长。
- 「去重」按歌名分组，忽略首尾空白和英文字母大小写。对照歌手、专辑、来源和文件路径后勾选要移出的记录。默认不选择任何歌曲。

## 播放设置

点击音量上方的模式按钮切换，设置保存在当前库。列表循环在曲尾回到第一首，列表随机按轮次播放且不改动歌单，顺序播放在最后一首后停止，单曲循环重复当前歌曲，禁用歌曲切换在当前歌曲结束后停止。与原版一致，所有模式均可手动上下首。在线来源的信息可以随歌单导入导出，当前播放器只播放有本地文件的歌曲。

## 隔离验证

标准 PCM WAV 已通过 Windows 11 WASAPI 播放验证。程序会根据设备混音格式自动转换采样率、声道和位深。测试模式会把诊断写入 `%TEMP%\lx-music-native-test.log`。

```powershell
.\build\native\lx-music-native-win64.exe --test-audio C:\Music\demo.wav
```
程序为单实例，各次验证之间先退出上一个窗口。`--test-db` 将文件导入内存预览，退出后不保留修改。`--library` 指定可持久化的原生测试库，请与已有的外部数据库分开。

```powershell
.\build\native\lx-music-native-win64.exe --test-db .\dist\lx_list_part_local.lxmc
.\build\native\lx-music-native-win64.exe --library .\build\native\demo.db
```
