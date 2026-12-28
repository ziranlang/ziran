"""Run Sleep's Hue bridge client on Kotlin/JVM and ZX against a self-signed bridge.

python3 -B tests/compiler/kotlin_sleep_https/hue.py ../../kryon/sleep

The bridge listens on 10.77.0.1:443 inside a private network namespace, so the
unchanged address filter and URLs apply and nothing leaves the test.
"""
import http.server
import json
import os
from pathlib import Path
import ssl
import subprocess
import sys
import tempfile
import threading

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_sleep import ROOT

IP = '10.77.0.1'
CALLS = '''
fun attempt(name: String, work: () -> String) {
    val result = try { work() } catch (e: HueError) { "HueError ${e.message}" }
        catch (e: java.io.IOException) { "IOException" }
        catch (e: IllegalStateException) { "IllegalStateException" }
    println("$name $result")
}
fun main() {
    val bridge = HueBridge("%s")
    attempt("pair") { bridge.pair(); "${bridge.user} ${bridge.pin.length}" }
    println(bridge.pin)
    val known = HueBridge("%s", bridge.pin, bridge.user)
    attempt("lights") { known.lights().joinToString { "${it.id}=${it.name}" } }
    attempt("illuminate") { known.illuminate("7", 200, 90000); "sent" }
    attempt("press") { HueBridge("%s", bridge.pin, "press").lights().toString() }
    attempt("broken") { HueBridge("%s", bridge.pin, "broken").lights().toString() }
    attempt("impostor") { HueBridge("%s", "00".repeat(32), "secret").lights().toString() }
}
''' % ((IP,) * 5)


class Bridge(http.server.BaseHTTPRequestHandler):
    def reply(self):
        body = self.rfile.read(int(self.headers.get('Content-Length') or 0)).decode()
        self.server.seen.append((self.command, self.path, self.headers.get('Content-Type'), body))
        status, answer = 200, [{'success': {}}]
        if self.path == '/api':
            answer = [{'success': {'username': 'user-1_A'}}]
        elif self.path == '/api/press/lights':
            answer = [{'error': {'type': 101}}]
        elif self.path == '/api/broken/lights':
            status = 503
        elif self.path == '/api/user-1_A/lights':
            answer = {'7': {'name': 'Zimmer ü', 'state': {'bri': 3}}, '2': {'name': 'Bed', 'state': {'bri': 1}},
                      '3': {'name': 'Plug', 'state': {}}, 'x': {}}
        payload = json.dumps(answer, ensure_ascii=False).encode()
        self.send_response(status)
        self.send_header('Content-Length', str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    do_GET = do_POST = do_PUT = reply

    def handle(self):
        try:
            super().handle()
        except OSError:
            pass  # A client that rejects the certificate closes the connection.

    def log_message(self, *args):
        pass


def bridge(tmp):
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256',
                    '-nodes', '-days', '1', '-subj', '/CN=001788fffe000000', '-keyout', tmp / 'key',
                    '-out', tmp / 'cert'], check=True, timeout=15, stderr=subprocess.DEVNULL)
    server = http.server.ThreadingHTTPServer((IP, 443), Bridge)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(tmp / 'cert', tmp / 'key')
    server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
    server.seen = []
    threading.Thread(target=server.serve_forever, args=(0.02,), daemon=True).start()
    return server


def jar(group, name, version):
    path, = (Path.home() / '.gradle/caches/modules-2/files-2.1' / group / name / version).glob(f'*/{name}-{version}.jar')
    return str(path)


def main():
    package = Path(sys.argv[1]).resolve() / 'src/main/java/xyz/waozi/sleep'
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        server = bridge(tmp)
        hue = (package / 'Hue.kt').read_text()
        source = tmp / 'Hue.kt'
        text = '\n'.join(line for line in hue[:hue.index('internal object Hue {')].splitlines()
                         if not line.startswith(('import android.', 'import kotlinx.')))
        source.write_text(text + CALLS)
        kotlin, org = 'org.jetbrains.kotlin', jar('org.json', 'json', '20180813')
        stdlib = jar(kotlin, 'kotlin-stdlib', '2.3.20')
        compiler = [stdlib, jar(kotlin, 'kotlin-compiler-embeddable', '2.3.20'),
                    jar(kotlin, 'kotlin-script-runtime', '2.3.20'), jar(kotlin, 'kotlin-reflect', '2.2.10'),
                    jar('org.jetbrains', 'annotations', '13.0'),
                    jar('org.jetbrains.kotlinx', 'kotlinx-coroutines-core-jvm', '1.8.0')]
        subprocess.run(['java', '-Xmx384m', '-cp', ':'.join(compiler),
                        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect', '-nowarn',
                        '-classpath', f'{stdlib}:{org}', '-d', tmp / 'classes', source], check=True, timeout=90)
        jvm = subprocess.check_output(['java', '-cp', f'{tmp / "classes"}:{stdlib}:{org}',
                                       'xyz.waozi.sleep.HueKt'], text=True, timeout=30)
        expected, server.seen = server.seen, []
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', tmp / 'hue.zx'], env=env,
                       check=True, timeout=60)
        zx = subprocess.check_output([ROOT / 'ziran', 'run', tmp / 'hue.zx'], env=env, text=True, timeout=60, cwd=ROOT)
        print(jvm, end='')
        assert zx == jvm, f'ZX printed\n{zx}'
        assert server.seen == expected, f'ZX sent {server.seen}\nKotlin/JVM sent {expected}'
        assert not any('secret' in path for _, path, _, _ in expected), 'an impostor received a request'
        assert 'impostor IOException' in jvm
    print(f'PASS ZX matched Kotlin/JVM: {len(expected)} bridge requests and every result')


if __name__ == '__main__':
    if os.environ.get('HUE_NAMESPACE') != '1':
        command = f'ip link set lo up && ip addr add {IP}/24 dev lo && exec "$0" "$@"'
        os.execvpe('unshare', ['unshare', '-rn', 'sh', '-c', command, sys.executable, '-B', *sys.argv],
                   dict(os.environ, HUE_NAMESPACE='1'))
    main()
