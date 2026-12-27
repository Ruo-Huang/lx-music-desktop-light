import sqlite3
from pathlib import Path
import sys
out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('native-desktop/tests/fixtures/legacy_sample.db')
out.parent.mkdir(parents=True, exist_ok=True)
if out.exists(): out.unlink()
con = sqlite3.connect(out)
cur = con.cursor()
cur.executescript('''CREATE TABLE playlists (id TEXT PRIMARY KEY, name TEXT NOT NULL, song_ids TEXT NOT NULL); CREATE TABLE favorites (song_id TEXT PRIMARY KEY, title TEXT, artist TEXT, added_at INTEGER); CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL); CREATE TABLE downloads (song_id TEXT PRIMARY KEY, file_path TEXT, state INTEGER, created_at INTEGER); INSERT INTO playlists VALUES ('pl-1','测试播放列表','song-1,song-2'); INSERT INTO favorites VALUES ('song-1','测试歌曲','测试歌手',1700000000); INSERT INTO settings VALUES ('theme','dark'); INSERT INTO downloads VALUES ('song-1','C:/Music/test.mp3',1,1700000000);''')
con.commit(); con.close(); print(out.resolve())
