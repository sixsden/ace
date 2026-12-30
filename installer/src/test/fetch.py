# The download code against a small server on this PC: right file, redirects, wrong size, missing, cut off, too slow, unsafe address, and what is sent along.
#   python fetch.py <tests.exe>
import hashlib, http.server, os, subprocess, sys, threading, time
body = bytes(range(256)) * 8000; heads = []; elsewhere = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        heads.append(dict(self.headers)); p = self.path
        if self.headers["Host"].startswith("localhost"): elsewhere.append(p)
        goal = {"/moved": "/zip", "/away": f"http://localhost:{self.server.server_port}/zip", "/round": "/round"}.get(p)
        if goal: self.send_response(302); self.send_header("Location", goal); self.end_headers(); return
        if p in ("/none", "/limit"): self.send_error(404 if p == "/none" else 403); return
        if p == "/slow": time.sleep(9)
        try:
            if p == "/drip": # one byte now and then
                self.send_response(200); self.end_headers()
                while True: self.wfile.write(b"x"); time.sleep(.5)
            if p == "/huge": self.send_response(200); self.end_headers(); [self.wfile.write(body) for _ in range(20)]; return
            self.send_response(200); self.send_header("Content-Length", str(len(body))); self.end_headers()
            self.wfile.write(body[:len(body) // 2] if p == "/cut" else body)
        except OSError: pass
        if p == "/cut": self.connection.close()
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); s.daemon_threads = True; threading.Thread(target=s.serve_forever, daemon=True).start()
def ask(*a): t = time.time(); r = subprocess.run([os.path.abspath(sys.argv[1]), *map(str, a)], capture_output=True, encoding="utf8", creationflags=0x08000000); return r.returncode, r.stdout.strip(), time.time() - t
def get(p, size=len(body)): return ask("fetch", p if "://" in p else base + p, size)
def text(p): return ask("text", base + p)
base = f"http://127.0.0.1:{s.server_port}"; right = lambda r: r[:2] == (0, hashlib.sha256(body).hexdigest()); no = lambda r: r[0] != 0; quick = lambda r: r[0] and r[2] < 15; bad = 0
for name, r, ok in (("right file", get("/zip"), right), ("moved", get("/moved"), right), ("moved to a host that is not GitHub", get("/away"), no), ("moved in a circle", get("/round"), no), ("too large", get("/zip", 1000), no), ("too small", get("/zip", len(body) + 1), no),
    ("not there", get("/none"), no), ("cut off", get("/cut"), no), ("http instead of https", get("http://localhost:1/x"), no), ("another host", get("https://example.com/x"), no), ("no server", get("http://127.0.0.1:9/x"), no),
    ("list", text("/zip"), lambda r: r[:2] == (0, str(len(body)))), ("list: refused", text("/limit"), no), ("list: huge", text("/huge"), no), ("list: no answer", text("/slow"), quick), ("list: byte by byte", text("/drip"), quick), ("list: moved away", text("/away"), no)):
    bad += not ok(r); print("ok   " if ok(r) else "WRONG", name, "|", r[1][:120].replace("\n", " "), f"| {r[2]:.1f} s")
print("sent along:", heads[0], "| the other host was asked" if elsewhere else ""); sys.exit(bool(bad or elsewhere))
