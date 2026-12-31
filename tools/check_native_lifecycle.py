"""Exercise normal Windows shutdown during startup and active silent playback."""
import argparse
import ctypes
import os
from pathlib import Path
import subprocess
import tempfile
import time
import wave

from measure_native_memory import find_window


def run_once(exe, active):
    with tempfile.TemporaryDirectory(prefix="lx-lifecycle-") as tmp:
        audio = Path(tmp) / "silence.wav"
        with wave.open(str(audio), "wb") as out:
            out.setparams((2, 2, 44100, 0, "NONE", ""))
            out.writeframes(bytes(44100 * 4 * 5))
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = subprocess.SW_HIDE
        proc = subprocess.Popen([exe, "--test-audio", audio], cwd=tmp, startupinfo=startup,
                                env=dict(os.environ, TEMP=tmp, TMP=tmp))
        try:
            deadline = time.monotonic() + 10
            log = Path(tmp) / "lx-music-native-test.log"
            while proc.poll() is None and time.monotonic() < deadline:
                window = find_window(proc.pid)
                if window and (not active or (log.exists() and b"streaming frames=" in log.read_bytes())):
                    break
                time.sleep(.01)
            else:
                raise RuntimeError(f"startup failed or timed out: {proc.poll()}")
            start = time.monotonic()
            if not ctypes.windll.user32.PostMessageW(window, 0x0010, 0, 0):
                raise ctypes.WinError()
            if proc.wait(timeout=5) != 0:
                raise RuntimeError(f"abnormal exit: {proc.returncode}")
            elapsed = time.monotonic() - start
            data = log.read_bytes()
            if b"WASAPI started" not in data or b"playback finished" not in data:
                raise RuntimeError("audio thread did not start and finish")
            return elapsed
        finally:
            if proc.poll() is None:
                proc.terminate()  # Only our isolated test process on failure.
                proc.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("player", type=Path)
    parser.add_argument("--runs", type=int, default=20)
    args = parser.parse_args()
    delays = [run_once(args.player.resolve(), i % 2) for i in range(args.runs)]
    print(f"{len(delays)} clean exits, maximum time from WM_CLOSE to exit {max(delays):.3f}s")
