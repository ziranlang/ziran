#!/usr/bin/env python3
"""On its own server the registry is reached directly, with the token; nothing else is."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import os
from pathlib import Path
import sys
from threading import Thread

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import registry  # noqa: E402

stored, tokens = {}, set()


class Server(BaseHTTPRequestHandler):
    def do_PUT(self):
        tokens.add(self.headers.get("Authorization"))
        stored[self.path] = self.rfile.read(int(self.headers["Content-Length"]))
        self.send_response(201)
        self.end_headers()

    def do_GET(self):
        data = stored.get(self.path.split("?")[0])
        self.send_response(404 if data is None else 200)
        self.end_headers()
        self.wfile.write(data or b"")

    def log_message(self, *_):
        pass


server = HTTPServer(("127.0.0.1", 0), Server)
Thread(target=server.serve_forever, daemon=True).start()
direct = f"http://127.0.0.1:{server.server_port}"
os.environ.pop("ZIRAN_REGISTRY", None)

os.environ["ZIRAN_REGISTRY_DIRECT"] = direct
package = registry.Registry(token="secret")
assert package.url == registry.DEFAULT_REGISTRY
assert package.put_file("z", "a", "1", "f.zx", b"data")
assert package.get_file("z", "a", "1", "f.zx", fresh=True) == b"data"
assert package.get_file("z", "a", "1", "none") is None
assert tokens == {"token secret"}
other = registry.Registry("https://registry.example", token="")
assert other.address == other.url == "https://registry.example"

for address in ("https://git.waozi.xyz.example", "http://127.0.0.1.example:3000", "http://10.0.0.1:3000",
                "http://127.0.0.1:3000/x", "http://127.0.0.1:3000\n"):
    os.environ["ZIRAN_REGISTRY_DIRECT"] = address
    try:
        registry.Registry(token="secret")
    except registry.RegistryError:
        continue
    raise SystemExit(f"accepted {address!r}")
del os.environ["ZIRAN_REGISTRY_DIRECT"]
assert registry.Registry(token="").address == registry.DEFAULT_REGISTRY
print("PASS only the registry's own server is reached directly")
