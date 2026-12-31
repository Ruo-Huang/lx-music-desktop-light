"""Windows-only baseline for the native player. No user library, music or network needed."""
import argparse
import ctypes as c
from ctypes import wintypes as win
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time
import wave


class MemoryCounters(c.Structure):
    # PROCESS_MEMORY_COUNTERS_EX in psapi.h
    _fields_ = [("cb", win.DWORD), ("PageFaultCount", win.DWORD)] + [
        (name, c.c_size_t) for name in (
            "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
            "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage",
            "PagefileUsage", "PeakPagefileUsage", "PrivateUsage")]


def find_window(pid):
    user = c.windll.user32
    user.FindWindowExW.restype = win.HWND
    window = None
    while True:
        window = user.FindWindowExW(None, win.HWND(window), "LXMusicNativeWindow", None)
        if not window:
            return None
        owner = win.DWORD()
        user.GetWindowThreadProcessId(win.HWND(window), c.byref(owner))
        if owner.value == pid:
            return win.HWND(window)


def memory(pid):
    kernel = c.windll.kernel32
    kernel.OpenProcess.restype = win.HANDLE
    handle = kernel.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    if not handle:
        raise c.WinError()
    try:
        m = MemoryCounters()
        m.cb = c.sizeof(m)
        if not c.windll.psapi.GetProcessMemoryInfo(win.HANDLE(handle), c.byref(m), m.cb):
            raise c.WinError()
        return [round(value / 1048576, 2) for value in
                (m.WorkingSetSize, m.PrivateUsage, m.PeakWorkingSetSize)]
    finally:
        kernel.CloseHandle(win.HANDLE(handle))


def measure(player, seconds):
    with tempfile.TemporaryDirectory(prefix="lx-baseline-") as tmp:
        if seconds:
            fixture = Path(tmp) / "silence.wav"
            with wave.open(str(fixture), "wb") as out:
                out.setparams((2, 2, 44100, 0, "NONE", ""))
                for _ in range(seconds):
                    out.writeframesraw(bytes(44100 * 4))
        else:
            fixture = Path(tmp) / "preview.json"
            songs = [{"id": str(i), "name": "Sample " + str(i), "source": "local",
                      "meta": {"filePath": "sample.wav"}} for i in range(1235)]
            fixture.write_text(json.dumps({"type": "playListPart_v2",
                                           "data": {"name": "Baseline", "list": songs}}),
                               encoding="utf-8")
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE
        args = [player, "--test-audio" if seconds else "--test-db", fixture]
        proc = subprocess.Popen(args, startupinfo=startup, cwd=tmp,
                                env=dict(os.environ, TEMP=tmp, TMP=tmp))
        try:
            deadline = time.monotonic() + 15
            while not find_window(proc.pid):
                if proc.poll() is not None or time.monotonic() > deadline:
                    raise RuntimeError("No test window. Close existing LX instances and retry.")
                time.sleep(0.05)
            time.sleep(5 if seconds else 60)
            if proc.poll() is not None:
                raise RuntimeError("Test player exited before sampling")
            sample = memory(proc.pid)
            if seconds:
                log = (Path(tmp) / "lx-music-native-test.log").read_text()
                if not any(x in log for x in ("streaming frames=", "converted frames=")) or "playback finished" in log:
                    raise RuntimeError("No active WASAPI playback at sample time")
                print(next(line for line in log.splitlines() if "WASAPI started" in line))
            return sample
        finally:
            if proc.poll() is None:
                window = find_window(proc.pid)
                if window:
                    c.windll.user32.PostMessageW(window, 0x0010, 0, 0)  # WM_CLOSE
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.terminate()  # Only the process created above, with an in-memory database.
                    proc.wait()
                    raise RuntimeError("Test instance failed to close cleanly")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path)
    parser.add_argument("--runs", type=int, default=3)
    options = parser.parse_args()
    if os.name != "nt" or options.runs < 1 or not options.player.is_file():
        parser.error("Supply a native player EXE and a positive run count on Windows")
    print("Single process, MiB: working set, private bytes, peak working set", flush=True)
    for duration in (15, 180, 0):
        scenario = f"{duration}s WAV" if duration else "1235 rows, idle"
        samples = []
        for _ in range(options.runs):
            samples.append(measure(options.player.resolve(), duration))
            print(scenario, samples[-1], flush=True)
        print(scenario, "median", [statistics.median(col) for col in zip(*samples)], flush=True)
