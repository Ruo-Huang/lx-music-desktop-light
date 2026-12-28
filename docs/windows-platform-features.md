# Windows 平台功能进度

- 系统托盘和托盘退出菜单基础已接入
- 桌面歌词透明置顶窗口基础已接入
- 多歌单会从 `playlists` 表自动读取，窗口顶部下拉框可切换歌单
- `tools/import_local_music.py` 可扫描本地目录并生成可直接读取的 SQLite 播放列表
- 播放/暂停、上一首、下一首支持 Windows 全局媒体按键，任务栏媒体会话仍待后续接入
- 歌曲播放时优先读取同目录 `.lrc`，缺少本地歌词时优先通过 LRCLIB 获取同步歌词，失败后回退到 Lyrics.ovh，并缓存到 `%LOCALAPPDATA%\LX Music Native\lyrics`
- 在线歌词请求失败不会中断音频播放，缓存文件有效期为 30 天，手动搜索歌词会强制刷新缓存

本地音乐导入示例

```powershell
python tools/import_local_music.py "D:\Music" "dist\local_music.db" --name "我的本地音乐"
build-shell2\lx-music.exe --test-db "dist\local_music.db"
```
- 窗口顶部提供“搜索歌词”按钮，网络请求有超时限制，避免网络异常长时间阻塞播放界面

- 歌词查询优先使用数据库中的独立标题和歌手字段，减少显示文本造成的误匹配
- 系统托盘菜单新增“清理歌词缓存”
