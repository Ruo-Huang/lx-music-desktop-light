# SQLite 样例与歌单预览

请先按[构建说明](../native-desktop/README.md)生成 Release 程序。以下 PowerShell 命令从工程根目录执行，每次新建独立目录。

## 四表旧样例只用于结构检查

`create_test_database.py` 会替换指定输出。它生成 playlists、favorites、settings、downloads 四张表，各一行，缺少新版导入需要的 playlist_songs。用下面的命令检查完整性。现行 `--test-db` 用于歌单预览，不再产出旧手册中的数据库报告。

```powershell
$dir = New-Item -ItemType Directory -Path (Join-Path 'build' ([guid]::NewGuid().ToString()))
python tools/create_test_database.py "$dir/legacy.db"
python -c "import sqlite3,sys,pathlib; c=sqlite3.connect(pathlib.Path(sys.argv[1]).resolve().as_uri()+'?mode=ro',uri=True); print(c.execute('pragma integrity_check').fetchone()[0]); print(c.execute('select name from sqlite_master order by name').fetchall())" "$dir/legacy.db"
```

## 预览含曲目明细的数据库

下面的命令读取指定的本地音乐目录。脚本递归收集文件路径，在目标库中替换 ID 为 `local-import` 的歌单。选择全新目标，避免覆盖现有歌单。用绝对路径扫描，确保程序换工作目录后仍可定位文件。

```powershell
$music = (Resolve-Path -LiteralPath (Read-Host '输入测试音乐目录')).Path
$dir = New-Item -ItemType Directory -Path (Join-Path 'build' ([guid]::NewGuid().ToString()))
python tools/import_local_music.py "$music" "$dir/local.db" --name "本地测试"
if ($LASTEXITCODE) { throw '创建测试库失败' }
.\build\native\lx-music-native-win64.exe --test-db "$dir/local.db"
```

启动前退出旧实例。核对歌单名称、条数和顺序，预览退出后不保存编辑。持久化验证另用新原生库，详见[数据兼容说明](database-compatibility.md)。
