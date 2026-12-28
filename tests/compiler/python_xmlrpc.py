"""Compare XML-RPC over the ZX HTTP service with a real loopback CPython server."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import threading
from xmlrpc.server import SimpleXMLRPCRequestHandler, SimpleXMLRPCServer

ROOT = Path(__file__).resolve().parents[2]
CLIENT = '''import xmlrpc.client as rpc
origin = 'http://127.0.0.1:{port}'
with rpc.ServerProxy(origin, headers=[('X-RPC', 'sum')], use_builtin_types=True) as proxy:
    print(proxy.math.add(9, -6))
    proxy('transport').encode_threshold = 1
    print(proxy.echo(b'abc\\x00\\xff'))
    print(len(proxy.echo('π' * 2000)))
    try:
        proxy.missing()
    except rpc.Fault as error:
        print(error.faultCode, error.faultString)
with rpc.ServerProxy(origin + '/unknown') as proxy:
    try:
        proxy.echo(1)
    except rpc.ProtocolError as error:
        print(error.url, error.errcode, error.errmsg)
'''


class Handler(SimpleXMLRPCRequestHandler):
    def do_POST(self):
        self.server.observed.append((self.path, self.headers.get('Content-Type'),
                                     self.headers.get('User-Agent'), self.headers.get('X-RPC'),
                                     self.headers.get('Content-Encoding')))
        super().do_POST()


def compare(server, folder):
    script = folder / 'client.py'
    image = folder / 'client.zx'
    script.write_text(CLIENT.format(port=server.server_address[1]), encoding='utf8')
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), NO_PROXY='127.0.0.1', no_proxy='127.0.0.1')
    subprocess.run([ROOT / 'build/ziran-compile', 'source', script, '-o', image],
                   cwd=folder, env=env, timeout=60, check=True)
    outputs = []
    for command in ([sys.executable, '-I', script], [ROOT / 'build/ziran-run', image]):
        server.observed = []
        result = subprocess.run(command, cwd=folder, env=env, timeout=30, capture_output=True)
        assert result.returncode == 0, result.stderr
        assert len(server.observed) == 5 and b'404 Not Found' in result.stdout, result.stdout
        outputs.append((result.stdout, result.stderr, server.observed))
    assert outputs[0] == outputs[1], outputs


if __name__ == '__main__':
    with SimpleXMLRPCServer(('127.0.0.1', 0), requestHandler=Handler, logRequests=False) as server:
        server.register_function(lambda a, b: a + b, 'math.add')
        server.register_function(lambda value: value, 'echo')
        worker = threading.Thread(target=server.serve_forever)
        worker.start()
        try:
            with tempfile.TemporaryDirectory(prefix='python-xmlrpc-') as folder:
                compare(server, Path(folder))
        finally:
            server.shutdown()
            worker.join()
    print('Python XML-RPC loopback calls, headers, compression, faults and HTTP errors passed')
