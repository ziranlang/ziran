"""Compile a Ziran web target and reload local browsers after edits."""
import argparse
import html
import importlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import mimetypes
import os
from pathlib import Path
import runpy
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import tomllib
from types import GeneratorType
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[2]
RELOAD = b'''<script>
(() => {
  let revision = REVISION;
  async function watch() {
    try {
      const result = await fetch('/__ziran/revision', {cache: 'no-store'});
      const update = await result.json();
      if (update.revision !== revision) {
        const links = document.querySelectorAll('link[rel="stylesheet"]');
        if (!update.css || revision + 1 !== update.revision || !links.length) {
          location.reload();
          return;
        }
        revision = update.revision;
        for (const link of links) {
          const url = new URL(link.href);
          if (url.origin !== location.origin) continue;
          url.searchParams.set('__ziran', revision);
          link.href = url.href;
        }
      }
    } catch { /* Reconnect when the development server restarts. */ }
    setTimeout(watch, 450);
  }
  watch();
})();
</script>'''


def entry(path):
    if not path.is_dir():
        return path
    manifest = path / 'ziran.toml'
    if manifest.is_file():
        config = tomllib.loads(manifest.read_text())
        entries = config.get('entries', {})
        source = (config.get('package', {}).get('entry') or config.get('app', {}).get('source')
                  or entries.get(path.name) or entries.get('main'))
        if source:
            return path / source
        if len(entries) == 1:
            return path / next(iter(entries.values()))
        if entries:
            raise ValueError('Multiple entries. Specify a source file or set [package] entry.')
    # A site can use main.js or app.js as a linked script.
    if (path / 'index.html').is_file():
        return path / 'index.html'
    for stem in ('main', 'src/main', 'app', 'src/app', 'index', 'src/index'):
        sources = [path / f'{stem}.{ext}' for ext in
                   ('lua', 'c', 'ts', 'tsx', 'js', 'jsx', 'mjs', 'html', 'htm', 'java', 'py', 'zx')]
        found = [item for item in sources if item.is_file()]
        if len(found) == 1:
            return found[0]
        if len(found) > 1:
            raise ValueError(f'Multiple {stem} files. Specify the source file to serve.')
    raise ValueError(f'No Ziran entry found in {path}')


def local_modules(api):
    # Include local helpers imported by the API, even outside the web root.
    for name, module in sys.modules.copy().items():
        source = getattr(module, '__file__', None)
        if (isinstance(source, str) and source.endswith('.py') and source != __file__
                and Path(source).is_relative_to(api.parent)):
            yield name, Path(source)


def snapshot(root, api):
    files = {}
    for directory, folders, names in os.walk(root):
        folders[:] = [name for name in folders if not name.startswith('.') and
                      name not in ('build', 'node_modules', '__pycache__')]
        for name in names:
            if name.startswith('.') or name.endswith(('~', '.swp')):
                continue
            file = Path(directory, name)
            try:
                files[file] = file.stat().st_mtime_ns
            except FileNotFoundError:
                pass
    if api:
        for file in (api, *(path for _, path in local_modules(api))):
            if file.is_file():
                files[file] = file.stat().st_mtime_ns
    return files


class Preview:
    def __init__(self, project, api, output):
        self.project = project
        self.root = project if project.is_dir() else project.parent
        self.api = api
        self.output = output
        self.revision = time.time_ns() // 1_000_000
        self.lock = threading.Lock()
        self.error = ''
        self.handle = None
        self.api_error = None
        self.dependencies = {api} if api else set()
        self.css = False
        if api:
            sys.path.insert(0, str(api.parent))

    def build(self, changed):
        with self.lock:
            if self.api and (not self.output.exists() or changed & self.dependencies):
                try:
                    # In-flight requests keep their existing function and module objects.
                    modules = dict(local_modules(self.api))
                    stale = {name for name, path in modules.items() if path in changed}
                    while stale:
                        name = stale.pop()
                        if name not in modules:
                            continue
                        path = modules.pop(name)
                        module = sys.modules.pop(name)
                        Path(importlib.util.cache_from_source(str(path))).unlink(missing_ok=True)
                        for parent in modules:
                            if any(obj is module or getattr(obj, '__module__', None) == name
                                   for obj in vars(sys.modules[parent]).values()):
                                stale.add(parent)
                    importlib.invalidate_caches()
                    self.handle = runpy.run_path(str(self.api))['handle']
                    self.dependencies = {self.api, *(path for _, path in local_modules(self.api))}
                    self.api_error = None
                except Exception as exc:
                    self.api_error = str(exc) or type(exc).__name__
                    # An import which failed on first load is absent from sys.modules.
                    if isinstance(exc, SyntaxError) and exc.filename:
                        failed = Path(exc.filename)
                        if failed.is_relative_to(self.api.parent):
                            self.dependencies.add(failed)
                    self.dependencies.update(path for _, path in local_modules(self.api))
                    print(self.api_error, file=sys.stderr, flush=True)
                if self.output.exists() and changed <= self.dependencies:
                    return
            try:
                shutil.rmtree(self.output, ignore_errors=True)
                self.output.mkdir()
                source = entry(self.project)
                command = [ROOT / 'ziran', 'build', source, '--target', 'web', '-o', self.output / 'index']
                print('Building', source, flush=True)
                result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        text=True, errors='replace')
                if result.returncode:
                    raise ValueError(result.stdout[-12000:] or 'Ziran build failed')
                if not (self.output / 'index.html').is_file():
                    raise ValueError('The web target produced no index.html')
                self.css = (not self.error and bool(changed) and source.suffix in ('.html', '.htm')
                            and all(file.suffix == '.css' for file in changed))
                self.error = ''
                print('Ready', flush=True)
            except Exception as exc:
                self.error = str(exc)
                self.css = False
                print(self.error, file=sys.stderr, flush=True)
            self.revision += 1

    def watch(self, previous):
        while True:
            current = snapshot(self.root, self.api)
            for path in self.dependencies - current.keys():
                if path.is_file():
                    current[path] = path.stat().st_mtime_ns
            if current != previous:
                changed = {path for path, _ in current.items() ^ previous.items()}
                previous = current
                self.build(changed)
                for path in self.dependencies - previous.keys():
                    if path.is_file():
                        previous[path] = path.stat().st_mtime_ns
            time.sleep(0.35)


class Handler(BaseHTTPRequestHandler):
    def handle(self):
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            pass

    def log_message(self, *args):
        pass

    def send(self, status, content, kind='application/json'):
        if kind == 'application/json' and not isinstance(content, bytes):
            content = json.dumps(content).encode()
        self.send_response(status)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(content)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(content)

    def events(self, status, stream):
        self.send_response(status)
        self.send_header('Content-Type', 'text/event-stream')
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        try:
            if self.command == 'HEAD':
                return
            for event in stream:
                frame = b': keepalive' if event is None else b'data: ' + json.dumps(event).encode()
                self.wfile.write(frame + b'\n\n')
        except (BrokenPipeError, ConnectionResetError):
            pass
        finally:
            stream.close()

    def serve(self):
        preview = self.server.preview
        path = unquote(urlsplit(self.path).path)
        host = self.headers.get('Host')
        if host not in (f'127.0.0.1:{self.server.server_port}', f'localhost:{self.server.server_port}'):
            return self.send_error(400)
        with preview.lock:
            revision = preview.revision
            if path == '/__ziran/revision':
                return self.send(200, {'revision': revision, 'css': preview.css})
            if preview.error:
                page = '<!doctype html><title>Ziran build failed</title><h1>Build failed</h1><pre>'
                data = (page + html.escape(preview.error) + '</pre>').encode()
                status, kind = 503, 'text/html'
            elif preview.api_error and path.startswith('/api/'):
                return self.send(503, {'error': preview.api_error})
            elif preview.handle and path.startswith('/api/'):
                handle = preview.handle
                data = None
            else:
                if self.command == 'POST':
                    return self.send_error(405)
                file = (preview.output / path.lstrip('/')).resolve()
                if file.is_dir():
                    file = (file / 'index.html').resolve()
                if not file.is_relative_to(preview.output) or not file.is_file():
                    return self.send_error(404)
                status, kind = 200, mimetypes.guess_type(file)[0] or 'application/octet-stream'
                data = file.read_bytes()
        if data is None:
            if self.command == 'POST' and self.headers.get('Origin') != 'http://' + host:
                return self.send_error(403)
            try:
                size = int(self.headers.get('Content-Length', 0))
                binary = self.headers.get_content_type() == 'application/octet-stream'
                if not 0 <= size <= (50 if binary else 1) * 1024 * 1024:
                    return self.send_error(413)
                raw = self.rfile.read(size)
                body = raw if binary else json.loads(raw) if size else None
                status, result = handle(self.command, path[4:], body)
            except ValueError as error:
                return self.send(400, {'error': str(error)})
            except Exception as error:
                return self.send(500, {'error': str(error)})
            # Once the stream has sent its headers, a second HTTP response is invalid.
            if isinstance(result, GeneratorType):
                return self.events(status, result)
            if isinstance(result, bytes):
                return self.send(status, result, 'application/octet-stream')
            return self.send(status, result)
        if kind == 'text/html':
            data += RELOAD.replace(b'REVISION', str(revision).encode())
            kind += '; charset=utf-8'
        self.send(status, data, kind)

    do_HEAD = do_GET = do_POST = serve


def main():
    parser = argparse.ArgumentParser(prog='ziran server', description=__doc__)
    parser.add_argument('project', type=Path, nargs='?', default=Path.cwd(), help='directory, source or ZX image')
    parser.add_argument('--port', type=int, default=4173)
    parser.add_argument('--api', type=Path, help='local Python handler for /api/ requests')
    args = parser.parse_args()
    if not args.project.exists() or not 0 <= args.port <= 65535:
        parser.error('Expected an existing project and a port between 0 and 65535')
    if args.api and not args.api.is_file():
        parser.error('API handler not found')
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    with tempfile.TemporaryDirectory(prefix='ziran-server-') as output:
        with ThreadingHTTPServer(('127.0.0.1', args.port), Handler) as server:
            preview = Preview(args.project.resolve(), args.api and args.api.resolve(), Path(output).resolve() / 'web')
            server.preview = preview
            print(f'http://127.0.0.1:{server.server_port}/', flush=True)
            preview.build(set(snapshot(preview.root, preview.api)))
            previous = snapshot(preview.root, preview.api)
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                preview.watch(previous)
            except KeyboardInterrupt:
                pass
            finally:
                server.shutdown()


if __name__ == '__main__':
    main()
