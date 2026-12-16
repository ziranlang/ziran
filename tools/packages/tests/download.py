"""Exercise the native installer's transfer policy against a loopback registry.

Run after `make -s build/ziran-compile`. Takes about three minutes, including
a transfer exceeding the former 60-second deadline and real stalled retries.
No public registry or credentials are used.
"""

import hashlib
import http.server
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time

compiler = str(Path(__file__).resolve().parents[3] / 'build/ziran-compile')
commit = '1' * 40
payload = b'x' * (66 * 4096)
manifest = json.dumps(dict(format=1, name='test/download', commit=commit,
    dirty=False, dependencies={}, entries={'index': dict(file='index.zx',
    sha256=hashlib.sha256(payload).hexdigest())})).encode()
mode = 'slow'
requests = []

class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass
    def do_GET(self):
        requests.append(self.path)
        data = manifest if self.path.endswith('manifest.json') else payload
        self.send_response(200)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        try:
            if data is manifest or mode == 'fast':
                self.wfile.write(data)
            elif mode == 'slow':
                for i in range(66):
                    self.wfile.write(data[i*4096:(i+1)*4096])
                    self.wfile.flush()
                    time.sleep(1)
            elif mode == 'stall':
                time.sleep(40)
            elif mode == 'corrupt':
                self.wfile.write(b'y' * len(data))
        except (BrokenPipeError, ConnectionResetError):
            pass

server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
server.daemon_threads = True
thread = threading.Thread(target=server.serve_forever, daemon=True)
thread.start()
try:
    with tempfile.TemporaryDirectory(prefix='breeze-download-') as tmp:
        root = Path(tmp)
        (root/'ziran.toml').write_text('[dependencies]\n"test/download" = "'+commit+'"\n')
        env = {**os.environ, 'ZIRAN_REGISTRY': f'http://127.0.0.1:{server.server_port}'}
        def run(command):
            return subprocess.run([compiler, command], cwd=root, env=env,
                capture_output=True, text=True, timeout=160)
        start = time.monotonic()
        result = run('update')
        elapsed = time.monotonic() - start
        assert result.returncode == 0, result.stderr
        assert elapsed > 60, elapsed
        assert sum(p.endswith('index.zx') for p in requests) == 1, requests
        baseline = {str(p.relative_to(root)): p.read_bytes() for p in root.rglob('*') if p.is_file()}
        print(f'PASS native package update completed once in {elapsed:.1f}s', flush=True)
        mode = 'corrupt'
        result = run('install')
        assert result.returncode != 0 and 'SHA-256' in result.stderr, result.stderr
        assert all((root/p).read_bytes() == data for p,data in baseline.items())
        print('PASS corrupt download rejected and previous install preserved', flush=True)
        mode = 'stall'
        start = time.monotonic()
        result = run('install')
        elapsed = time.monotonic() - start
        assert result.returncode != 0 and 'curl failed' in result.stderr, result.stderr
        assert 30 <= elapsed < 150, elapsed
        assert all((root/p).read_bytes() == data for p,data in baseline.items())
        print(f'PASS stalled transfer failed in {elapsed:.1f}s with previous install preserved', flush=True)
finally:
    server.shutdown()
    server.server_close()
    thread.join()
