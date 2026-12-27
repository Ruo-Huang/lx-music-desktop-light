# LXMC 转 SQLite 测试

```powershell
python tools/convert_lxmc_to_database.py `
  dist/lx_list_part_local.lxmc `
  dist/lxmc_import_test.db

.uild-nativelx-music.exe --test-db `
  "$PWD\dist\lxmc_import_test.db"
```

转换结果保留播放列表、歌曲顺序、歌曲名称、歌手、专辑、时长和本地文件路径。原始 `.lxmc` 文件不会被修改。
