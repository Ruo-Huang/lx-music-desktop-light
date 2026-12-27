# Native Desktop

这是 LX Music 的 C++20 Windows 11 原生桌面重构目录。原 Electron 工程仍位于仓库原有目录，两个版本并行维护以保证兼容迁移。

## 目录

- `src/core` 播放器状态和事件总线
- `src/storage` 配置与 SQLite 兼容读取
- `src/audio` 音频引擎与 WASAPI 输出
- `src/platform/windows` Win32 主窗口
- `tests` 核心 smoke tests

## 构建

```powershell
cmake -S . -B build-native -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-native --parallel
ctest --test-dir build-native --output-on-failure
```

GitHub Actions 会在 Windows Runner 上生成 `lx-music-native-win64.exe` 和 `SHA256SUM.txt`，下载后应先校验 SHA-256。

## 已验证的音频路径

标准 PCM WAV 已通过 Windows 11 WASAPI 播放验证。程序会根据设备混音格式自动转换采样率、声道和位深。测试模式会把诊断写入 `%TEMP%\lx-music-native-test.log`。

```powershell
lx-music.exe --test-audio C:\Music\demo.wav
```
## SQLite 迁移测试

不修改旧数据库，生成表结构分类报告：

```powershell
lx-music.exe --test-db C:\path\旧版\data.db
```

报告位置：`%TEMP%\lx-music-native-db-report.json`。报告包含所有表，以及识别为播放列表、收藏、设置和下载候选的表名。

## 原生界面优化

原生窗口使用固定行高列表和内存过滤，窗口缩放时动态调整搜索栏、歌曲列表和底部播放区域。后续会继续把播放队列和音频状态事件接入底部播放栏。
