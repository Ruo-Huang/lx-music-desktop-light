#!/usr/bin/env python3
"""Create a native playlist database from local MP3, FLAC, WAV and AAC files."""
import argparse, pathlib, sqlite3

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder", type=pathlib.Path)
    ap.add_argument("database", type=pathlib.Path)
    ap.add_argument("--name", default="本地音乐")
    args = ap.parse_args()
    files = sorted(p for p in args.folder.rglob("*") if p.is_file() and p.suffix.lower() in {".mp3", ".flac", ".wav", ".aac", ".m4a", ".ogg"})
    args.database.parent.mkdir(parents=True, exist_ok=True)
    with sqlite3.connect(args.database) as db:
        db.executescript("""
        CREATE TABLE IF NOT EXISTS playlists(id TEXT PRIMARY KEY, name TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS playlist_songs(id INTEGER PRIMARY KEY AUTOINCREMENT, playlist_id TEXT NOT NULL, position INTEGER NOT NULL, title TEXT, artist TEXT, album TEXT, duration TEXT, file_path TEXT NOT NULL);
        CREATE TABLE IF NOT EXISTS favorites(song_id TEXT PRIMARY KEY, title TEXT, artist TEXT, file_path TEXT);
        CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT);
        CREATE TABLE IF NOT EXISTS downloads(id TEXT PRIMARY KEY, title TEXT, file_path TEXT);
        """)
        pid = "local-import"
        db.execute("INSERT OR REPLACE INTO playlists(id,name) VALUES(?,?)", (pid, args.name))
        db.execute("DELETE FROM playlist_songs WHERE playlist_id=?", (pid,))
        db.executemany("INSERT INTO playlist_songs(playlist_id,position,title,artist,album,duration,file_path) VALUES(?,?,?,?,?,?,?)", [(pid, i, p.stem, "", "", "", str(p)) for i, p in enumerate(files)])
    print(f"imported {len(files)} songs into {args.database}")

if __name__ == "__main__":
    main()
