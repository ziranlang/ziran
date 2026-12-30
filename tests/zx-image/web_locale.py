#!/usr/bin/env python3
"""The locale functions of a page's program give what the browser itself gives.

usage: web_locale.py [--show] [BROWSER...]

BROWSER is one of those of live_browsers.py; without one, chromium. A page runs
web_locale.js as it stands, then as the ZX program that the web build makes of it."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import queue
import subprocess
import tempfile
import threading

from live_browsers import browser
from live_code import ROOT

SOURCE = ROOT / "tests/zx-image/web_locale.js"
# The program ends with a line of its own, in either form.
SETUP = """<script>
const lines = { browser: [], program: [] };
const answer = (result) =>
  fetch("result", { method: "POST", body: JSON.stringify({ agent: navigator.userAgent, ...result }) });
new Function("console", SOURCE)({ log: (line) => line === "end" || lines.browser.push(line) });
console.log = (line) => {
  if (line !== "end") lines.program.push(line);
  else answer(lines);
};
addEventListener("error", (event) => answer({ broken: String(event.message) }));
addEventListener("unhandledrejection", (event) => answer({ broken: String(event.reason) }));
</script>"""
KINDS = {".js": "text/javascript", ".mjs": "text/javascript", ".wasm": "application/wasm",
         ".html": "text/html"}


# The program lists what ECMA-402 asks for. Browsers also list two old calendars, and
# not all of them the zones without a region.
OPTIONAL = {"calendars": ("islamic", "islamic-rgsa"), "zones": ("UTC", "Etc/")}


def comparable(line):
    name, _, values = line.partition(": ")
    if name == "calendars":
        return [value for value in json.loads(values) if value not in OPTIONAL[name]]
    if name == "zones":
        return [value for value in json.loads(values) if not value.startswith(OPTIONAL[name])]
    return line


def serve(folder):
    results = queue.Queue()

    class Handler(BaseHTTPRequestHandler):
        def answer(self, body, kind):
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            path = folder / (self.path.split("?")[0].strip("/") or "page.html")
            if not path.is_file():
                self.send_error(404)
                return
            body = path.read_bytes()
            if path.name == "page.html":
                setup = SETUP.replace("SOURCE", json.dumps(SOURCE.read_text()))
                body = body.replace(b"<body>", b"<body>" + setup.encode(), 1)
            self.answer(body, KINDS.get(path.suffix, "application/octet-stream"))

        def do_POST(self):
            results.put(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
            self.answer(b"", "text/plain")

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, results


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--show", action="store_true", help="print every wrong line")
    parser.add_argument("browser", nargs="*", default=["chromium"])
    options = parser.parse_args()
    failed = False
    with tempfile.TemporaryDirectory(prefix="locale-") as folder:
        page = Path(folder).resolve()
        subprocess.run([ROOT / "build/ziran-compile", "build", SOURCE, "--target", "web",
                        "-o", page / "page"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        server, results = serve(page)
        for name in options.browser:
            work = page / name
            work.mkdir()
            with browser(name, f"http://127.0.0.1:{server.server_port}/", work):
                try:
                    result = results.get(timeout=300)
                except queue.Empty:
                    raise SystemExit(f"FAIL {name} did not answer")
            if "broken" in result:
                raise SystemExit(f"FAIL {name}: {result['broken']}")
            expected, got = result["browser"], result["program"]
            wrong = [(a, b) for a, b in zip(expected, got) if comparable(a) != comparable(b)]
            for a, b in wrong if options.show else wrong[:20]:
                print(f"FAIL {name}\n  browser {a}\n  program {b}")
            failed |= bool(wrong) or len(expected) != len(got)
            print(f"{'FAIL' if wrong or len(expected) != len(got) else 'PASS'} {name}: "
                  f"{len(got) - len(wrong)} of {len(expected)} lines, {result['agent']}")
        server.shutdown()
    raise SystemExit(failed)


if __name__ == "__main__":
    main()
