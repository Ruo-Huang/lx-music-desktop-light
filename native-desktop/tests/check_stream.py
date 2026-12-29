"""Exercise the Windows player on silent PCM sent by a loopback HTTP server."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from io import BytesIO
from threading import Thread
import subprocess
import sys
import wave


def silence():
    buffer = BytesIO()
    with wave.open(buffer, "wb") as wav:
        wav.setparams((1, 2, 44100, 0, "NONE", ""))
        wav.writeframes(bytes(2 * 44100 * 2))
    return buffer.getvalue()


class Handler(BaseHTTPRequestHandler):
    data = silence()
    protocol_version = "HTTP/1.1"

    def serve(self, head=False):
        if self.path != "/silence.wav":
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
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        Thread(target=server.serve_forever, daemon=True).start()
        try:
            subprocess.run([sys.argv[1], "--stream-check", str(server.server_port)],
                           check=True, timeout=30)
        finally:
            server.shutdown()
