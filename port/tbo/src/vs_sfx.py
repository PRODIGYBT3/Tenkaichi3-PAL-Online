#!/usr/bin/env python3
"""The sounds of the page before an online fight and of a tournament's champion (PAL port): has a browser render vs_sfx.html (its audio engine is the
synthesizer) and writes what it posts back. Only this computer is listened to, for as long as it takes.
    python port/tbo/src/vs_sfx.py port/tbo/sfx [the browser's program: Edge or Chrome]"""
import base64, http.server, json, pathlib, subprocess, sys, tempfile, threading

here = pathlib.Path(__file__).resolve().parent
out = pathlib.Path(sys.argv[1])
browser = sys.argv[2] if len(sys.argv) > 2 else r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
done = threading.Event()


class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def do_GET(self):
        body = (here / "vs_sfx.html").read_bytes() if self.path == "/" else b""
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        data = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        for k, v in data.items():
            name = "".join(c for c in k if c.isalnum() or c == "_")
            (out / (name + ".wav")).write_bytes(base64.b64decode(v))
            print(name)
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()
        done.set()


s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
threading.Thread(target=s.serve_forever, daemon=True).start()
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    p = subprocess.Popen([browser, "--headless=new", "--disable-gpu", "--no-first-run", "--remote-debugging-port=0", "--user-data-dir=" + d, f"http://127.0.0.1:{s.server_port}/"],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    ok = done.wait(120)
    subprocess.run(["taskkill", "/T", "/F", "/PID", str(p.pid)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) if sys.platform == "win32" else p.kill()
    p.wait()
sys.exit(0 if ok else "the browser posted nothing")