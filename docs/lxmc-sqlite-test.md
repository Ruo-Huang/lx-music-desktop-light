# LXMC、SQLite 与导出往返验证

常规使用可以直接导入 LX v2 歌单，无需转换。以下流程用于核对本地单歌单样本。先按[构建说明](../native-desktop/README.md)构建支持 zlib 的版本，退出其他原生实例。在仓库根目录执行 PowerShell 命令。

## 任意本地单歌单

`convert_lxmc_to_database.py` 处理 gzip 压缩、`data.list` 为歌曲数组的单歌单。它会替换目标数据库，因此每次使用新目录。转换库只保留部分字段，原始 LXMC 应单独保留。

```powershell
$src = (Resolve-Path -LiteralPath (Read-Host '输入单歌单 LXMC 文件路径')).Path
$dir = New-Item -ItemType Directory -Path (Join-Path 'build' ([guid]::NewGuid().ToString()))
python tools/convert_lxmc_to_database.py "$src" "$dir/converted.db"
if ($LASTEXITCODE) { throw '转换失败' }
.\build\native\lx-music-native-win64.exe --test-db "$dir/converted.db"
```

预览中检查歌单名、歌曲顺序、歌手、专辑和时长。转换不会打包音频，路径存在性需要另查。

## 原交接的 1,235 首固定样本

以下测试要求指定条数和本地文件，样本不在 Git 仓库中。无样本时可运行 `ctest --test-dir build/native -R lx-playlist --output-on-failure` 检查合成用例。

```powershell
$out = Join-Path 'build/native' ("roundtrip-" + [guid]::NewGuid().ToString() + ".lxmc")
.\build\native\lx-playlist-tests.exe .\dist\lx_list_part_local.lxmc .\dist\lxmc_import_test.db $out
if ($LASTEXITCODE) { throw '歌单对照失败' }
```

测试先按顺序比较标题、歌手、专辑、文件路径、时长和歌曲 ID，再把 LXMC 导出到全新路径，重新导入并比较总数、歌曲 ID 与路径。输出含本地文件路径，留在本机。原交接的 `verify.py` 对转换前后另核对歌单 ID 与位置，范围见[验收记录](native-validation.md)。
