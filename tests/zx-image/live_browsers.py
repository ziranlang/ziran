#!/usr/bin/env python3
"""The programs of live_code.py in a page of each browser.

usage: live_browsers.py [--show] BROWSER [SOURCE...]

BROWSER is chromium, firefox, webkit (WebKitGTK, the engine of Safari) or android
(Chrome on the attached phone). Every program runs in the page in the four ways of
live_code.py and must print what it prints natively. --show prints the output, for
programs that measure themselves, instead of comparing it."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import contextlib
import fcntl
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import queue
import signal
import subprocess
import tempfile
import threading

from live_code import MODES, ROOT, engine, outcome, programs, run

PAGE = """<!DOCTYPE html><meta charset="utf-8"><title>Live code</title>
<script src="engine.js"></script><script type="module">
const send = (result) => fetch("result", { method: "POST", body: JSON.stringify(result) });
const once = (name, mode, image) => new Promise((resolve) => {
  const bytes = [], notes = [];
  const end = (failed) => resolve({ name, mode, failed, note: notes.join("\\n").slice(-300),
    output: bytes.map((byte) => byte & 255), ...zxLiveStatistics });
  globalThis.zxLiveCode = mode;
  globalThis.zxLiveStatistics = { functions: 0, modules: 0, bytes: 0, longest: 0 };
  startEngine({ arguments: ["/program.zx"], stdout: (byte) => byte !== null && bytes.push(byte),
    printErr: (text) => notes.push(text), onExit: (code) => end(code !== 0),
    onAbort: (reason) => { notes.push(String(reason)); end(true); },
    preRun: (module) => module.FS.writeFile("/program.zx", image) })
    .catch((error) => { notes.push(String(error)); end(true); });
});
try {
  // One page for each program: a page keeps the memory of every engine it had, and a
  // phone has little.
  const at = Number(location.search.slice(1));
  const name = (await (await fetch("programs")).json())[at];
  if (name) {
    const image = new Uint8Array(await (await fetch("image/" + name)).arrayBuffer());
    for (const mode of MODES) {
      await send({ starts: name, mode });
      await send(await once(name, mode, image));
    }
    location.replace("?" + (at + 1));
  } else {
    await send({ done: navigator.userAgent });
  }
} catch (error) {
  await send({ broken: String(error) });
}
</script>"""


def serve(work, images):
    results = queue.Queue()

    class Handler(BaseHTTPRequestHandler):
        def answer(self, body, kind):
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            path = self.path.split("?")[0].strip("/")
            if not path:
                self.answer(PAGE.replace("MODES", json.dumps(MODES)).encode(), "text/html")
            elif path == "programs":
                self.answer(json.dumps(list(images)).encode(), "application/json")
            elif path.startswith("image/"):
                self.answer(images[path[6:]].read_bytes(), "application/octet-stream")
            elif path in ("engine.js", "engine.wasm"):
                kind = "text/javascript" if path.endswith("js") else "application/wasm"
                self.answer((work / path).read_bytes(), kind)
            else:
                self.send_error(404)

        def do_POST(self):
            results.put(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
            self.answer(b"", "text/plain")

        def log_message(self, *_):
            pass

    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, results


def adb(*command):
    return subprocess.run(["adb", *command], check=True, capture_output=True, text=True).stdout


@contextlib.contextmanager
def phone(address):
    """One tab in Chrome on the attached phone, while no other test uses it."""
    port = "tcp:" + address.rsplit(":", 1)[1].strip("/")
    lock = Path.home() / ".cache/harmony/moto.lock"
    lock.parent.mkdir(parents=True, exist_ok=True)
    with lock.open("a") as held:
        fcntl.flock(held, fcntl.LOCK_EX)
        if "mWakefulness=Awake" not in adb("shell", "dumpsys", "power"):
            raise SystemExit("FAIL the phone sleeps")
        adb("reverse", port, port)
        try:
            # The name makes Chrome use the same tab again the next time.
            adb("shell", "am", "start", "-a", "android.intent.action.VIEW", "-d", address,
                "--es", "com.android.browser.application_id", "live-code", "com.android.chrome")
            yield
        finally:
            adb("reverse", "--remove", port)
            adb("shell", "input", "keyevent", "KEYCODE_HOME")


@contextlib.contextmanager
def browser(name, address, work):
    """Open ADDRESS in a private profile, on a display of its own."""
    if name == "android":
        with phone(address):
            yield
        return
    profile = work / "profile"
    profile.mkdir()
    commands = {
        "chromium": ["chromium", "--headless=new", "--no-first-run",
                     f"--user-data-dir={profile}", address],
        "firefox": ["firefox", "--headless", "--no-remote", "--profile", profile, address],
        "webkit": ["xvfb-run", "-a", "/usr/lib/x86_64-linux-gnu/webkit2gtk-4.1/MiniBrowser",
                   "--private", address],
    }
    environment = dict(os.environ, HOME=str(profile), XDG_CACHE_HOME=str(profile / "cache"),
                       GDK_BACKEND="x11", LIBGL_ALWAYS_SOFTWARE="1")
    for key in ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS"):
        environment.pop(key, None)
    process = subprocess.Popen([str(part) for part in commands[name]], env=environment,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               start_new_session=True)
    try:
        yield
    finally:
        os.killpg(process.pid, signal.SIGTERM)
        process.wait()


def build(work, item):
    name, source = item
    image = work / f"{name.replace('/', '-').replace('.', '-')}.zx"
    built = run([ROOT / "build/ziran-compile", "build", source, "--target", "zx", "-o", image],
                cwd=ROOT)
    if built.returncode:
        raise SystemExit(f"{name}: {built.stderr.decode()[-300:]}")
    return image.stem, image, outcome([ROOT / "build/ziran-run", image])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--show", action="store_true")
    parser.add_argument("browser", choices=("chromium", "firefox", "webkit", "android"))
    parser.add_argument("source", nargs="*")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="live-") as folder:
        work = Path(folder).resolve()
        engine(work, page=True)
        with ThreadPoolExecutor(4) as pool:
            built = list(pool.map(lambda item: build(work, item),
                                  programs(work, options.source).items()))
        native = {name: expected for name, _, expected in built}
        server, results = serve(work, {name: image for name, image, _ in built})
        wrong, longest, translated, running = [], 0, 0, "nothing"
        with browser(options.browser, f"http://127.0.0.1:{server.server_port}/", work):
            while True:
                try:
                    result = results.get(timeout=300)
                except queue.Empty:
                    raise SystemExit(f"FAIL {options.browser} stopped answering in {running}")
                if "broken" in result:
                    raise SystemExit(f"FAIL {options.browser}: {result['broken']}")
                if "done" in result:
                    break
                if "starts" in result:
                    running = f"{result['starts']} ({result['mode']})"
                    continue
                name, mode = result["name"], result["mode"]
                longest = max(longest, result["longest"])
                translated += result["functions"]
                got = bytes(result["output"]), result["failed"]
                if options.show:
                    print(f"== {name} {mode}\n{got[0].decode(errors='replace')}")
                elif got != native[name][:2]:
                    wrong.append(f"{name} {mode}: {got} {result['note']}\n"
                                 f"  expected {native[name][:3]}")
        server.shutdown()
    for text in wrong:
        print(f"FAIL {text}")
    if wrong:
        raise SystemExit(1)
    print(f"PASS {len(native)} programs in {options.browser}, {result['done']}: "
          f"{translated} functions and loops translated, longest slice {longest:.1f} ms")


if __name__ == "__main__":
    main()
