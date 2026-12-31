# 数据兼容与恢复边界

原生 v5 继续使用独立的原生库。默认位置为 `%LOCALAPPDATA%\LX Music Native\playlists.db`。测试包里通过 `--library` 创建的库与默认库彼此独立。

| 操作 | 读取内容 | 写入范围 |
|---|---|---|
| `--test-db <文件>` | 与歌单导入相同的格式 | 将歌单复制到内存。退出丢弃改动。播放时联网开关及歌词缓存仍适用。 |
| 界面「导入歌单」 | LX v2 单歌单、全部歌单，或下述兼容 SQLite 表 | 导入当前原生库。重名自动加序号。SQLite 来源只读打开。 |
| `--library <原生库>` | 原生库及其选项、当前选择和下载记录 | 可写，启动时创建或升级表。请使用新文件或原生库副本。 |
| 「导出歌单」 | 当前或全部歌单 | 写入 LX v2 JSON 或 gzip 压缩的 LXMC。保留歌曲来源信息和本地路径，不包含音频、音源脚本、设置或下载历史。 |

## 可以导入哪些数据

- LX v2 的 `playListPart_v2` 或 `playList_v2` 可直接导入。已有备份优先走这条路径，以保留在线曲目所需的元数据。
- 原生库通过 `lx_lists` 和 `lx_tracks` 导入歌单，读取可用的 `source` 与 `backup`。旧数据缺少在线来源时，从原始 LXMC 重新导入。歌单导入不会合并 `lx_options`、`lx_selection`、`lx_downloads`。
- 转换库需要 `playlists` 和 `playlist_songs`。歌曲表至少应包含 `playlist_id`、`position`、`title`、`artist`、`album`、`duration`、`file_path`。按位置读取，兼容可选的 `song_id`、`source`。只有 `playlists.song_ids` 的四表旧样例无法提供这些明细。
- 对任意旧版数据库、收藏、同步配置和历史下载的整体迁移尚未验收。只读扫描和表结构识别不代表数据已经迁移。

## 建议的恢复演练

完全退出播放器后复制原生库和同目录相关日志文件，保留原件。先用 `--test-db` 预览，随后用 `--library` 指向单独的测试库执行导入。对照歌单数、歌曲顺序、来源、时长和文件路径，重启验证持久化。失败时退出测试实例，重新打开原库。完整库可能包含明文音源脚本及用户路径，应保留在本地。

[样例库验证](sqlite-test.md) · [LXMC 转换及往返](lxmc-sqlite-test.md) · [存储实现](../native-desktop/src/storage/playlist_store.cpp)
