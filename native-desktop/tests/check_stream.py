"""Exercise loopback playback with silence or an explicitly requested local fixture."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from threading import Thread
import subprocess
import sys
import wave
from pathlib import Path


def silence():
    buffer = BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setparams((1, 2, 44100, 0, "NONE", ""))
        wav.writeframes(bytes(2 * 44100 * 2))
    return buffer.getvalue()


class Handler(BaseHTTPRequestHandler):
    data = silence()
    protocol_version = "HTTP/1.1"

    route = "/silence.wav"

    def serve(self, head=False):
        if self.path != self.route:
            self.send_error(404)
            return
        requested = self.headers.get("Range", "")
        first, last = 0, len(self.data) - 1
        if requested:
            start, _, end = requested.partition("=")[2].partition("-")
            if not start.isdigit() or int(start) > last or (end and not end.isdigit()):
                self.send_error(416)
                return
            first, last = int(start), min(last, int(end or last))
            if first > last:
                self.send_error(416)
                return
        self.send_response(206 if requested else 200)
        if requested:
            self.send_header("Content-Range", f"bytes {first}-{last}/{len(self.data)}")
        self.send_header("Content-Type", "audio/wav")
        self.send_header("Content-Length", str(last - first + 1))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Connection", "close")
        self.end_headers()
        if not head:
            try:
                self.wfile.write(self.data[first:last + 1])
            except ConnectionError:
                pass

    def do_GET(self):
        self.serve()

    def do_HEAD(self):
        self.serve(head=True)


if __name__ == "__main__":
    mode = "--stream-check"
    args = []
    if sys.argv[2:3] == ["--source-replay"]:
        repeats = int(sys.argv[3]) if len(sys.argv) > 3 else 1
        if not 1 <= repeats <= 50:
            raise ValueError("request between 1 and 50 replays")
        args = [str(repeats)]
        mode = "--source-replay"
        Handler.route = "/sample.wav"
        # Use a short portion of the local PCM fixture, served on loopback only.
        with wave.open(str(Path("dist/test.wav")), "rb") as source:
            buffer = BytesIO()
            with wave.open(buffer, "wb") as output:
                output.setparams(source.getparams())
                output.writeframes(source.readframes(15 * source.getframerate()))
            Handler.data = buffer.getvalue()
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            subprocess.run([sys.argv[1], mode, str(server.server_port), *args],
                           check=True, timeout=120 + repeats * 10 if args else 30)
        finally:
            server.shutdown()
