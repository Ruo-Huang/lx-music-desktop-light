# LX Music Native Desktop

这是面向 Windows 11 的 C++20 原生桌面重构起点。工程使用 Win32/Direct2D/WASAPI 的平台层扩展点，核心模块保持跨平台，Linux 可用于自动构建和交叉编译流水线。

## 当前交付

- CMake + Ninja 预设，支持 Windows MSVC 和 Linux
- 单一主进程的核心状态模型和线程安全事件总线
- 可替换的音频引擎接口
- 配置文件读写基础实现
- Windows 入口预留，非 Windows 环境可运行核心 smoke test
- GitHub Actions 构建与测试

## 构建

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc-release
ctest --test-dir build/windows-msvc -C Release --output-on-failure
```

Windows 原生 UI、WASAPI、SQLite 迁移、QuickJS 兼容层和旧版数据读取将在此骨架上逐步接入。由于当前目录没有原始 Electron 源码、数据库样本或仓库 remote，本次没有伪造迁移结果。
