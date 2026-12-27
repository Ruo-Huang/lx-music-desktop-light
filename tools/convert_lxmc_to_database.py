import gzip
import json
import sqlite3
from pathlib import Path
import sys

src = Path(sys.argv[1])
out = Path(sys.argv[2]) if len(sys.argv) > 2 else src.with_suffix('.db')
with gzip.open(src, 'rt', encoding='utf-8') as f:
    payload = json.load(f)
data = payload.get('data', {})
playlist_id = data.get('id', 'lxmc-import')
playlist_name = data.get('name', 'Imported LX Music Playlist')
songs = data.get('list', [])
out.parent.mkdir(parents=True, exist_ok=True)
if out.exists(): out.unlink()
con = sqlite3.connect(out)
cur = con.cursor()
cur.executescript('''
CREATE TABLE playlists (id TEXT PRIMARY KEY, name TEXT NOT NULL, song_ids TEXT NOT NULL);
CREATE TABLE playlist_songs (playlist_id TEXT NOT NULL, position INTEGER NOT NULL, song_id TEXT NOT NULL, title TEXT, artist TEXT, album TEXT, duration TEXT, file_path TEXT, PRIMARY KEY (playlist_id, position));
CREATE TABLE favorites (song_id TEXT PRIMARY KEY, title TEXT, artist TEXT, added_at INTEGER);
CREATE TABLE settings (key TEXT PRIMARY KEY, value TEXT NOT NULL);
CREATE TABLE downloads (song_id TEXT PRIMARY KEY, file_path TEXT, state INTEGER, created_at INTEGER);
''')
ids=[]
for pos, song in enumerate(songs):
    meta = song.get('meta') or {}
    sid = str(song.get('id') or meta.get('songId') or f'{playlist_id}-{pos}')
    ids.append(sid)
    cur.execute('INSERT INTO playlist_songs VALUES (?,?,?,?,?,?,?,?)', (playlist_id, pos, sid, song.get('name',''), song.get('singer',''), meta.get('albumName',''), song.get('interval',''), meta.get('filePath','')))
cur.execute('INSERT INTO playlists VALUES (?,?,?)', (playlist_id, playlist_name, ','.join(ids)))
con.commit(); con.close()
print(json.dumps({'output': str(out.resolve()), 'playlist': playlist_name, 'songs': len(songs)}, ensure_ascii=False))
