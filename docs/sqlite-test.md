# SQLite 测试数据库

无需提供真实用户数据库，可以生成内置样例：

```powershell
python tools/create_test_database.py native-desktop/tests/fixtures/legacy_sample.db
```

然后执行：

```powershell
.uild-native\lx-music.exe --test-db `
  "$PWD\native-desktop\tests\fixtures\legacy_sample.db"
```

报告输出到 `%TEMP%\lx-music-native-db-report.json`。样例包含播放列表、收藏、设置和下载记录四类表。
