"""Run python3 -B tests/compiler/kotlin_sleep_https/check.py ../../kryon/sleep with a built SDK."""

import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import shlex
import ssl
import subprocess
import sys
import tempfile
import threading
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_sleep import ROOT, run_jvm

CASES = {
    '/accepted': (202, 'Webhook accepted (HTTP 202).'),
    '/redirect': (307, 'Redirect refused. Save the final HTTPS address.'),
    '/error': (503, 'Webhook rejected (HTTP 503). Check the destination.'),
}
BODY = b'{"event":"SLEEP_TRACKING_STARTED","timestamp":1700000000123}'


def certificates(tmp):
    def openssl(*args):
        subprocess.run(['openssl', *args], cwd=tmp, check=True, timeout=15)

    openssl('req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256',
            '-nodes', '-keyout', 'ca.key', '-out', 'ca.pem', '-days', '1',
            '-subj', '/CN=Sleep test CA', '-addext', 'basicConstraints=critical,CA:TRUE')
    openssl('req', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:P-256', '-nodes',
            '-keyout', 'server.key', '-out', 'server.csr', '-subj', '/CN=127.0.0.1')
    (tmp / 'extensions').write_text('subjectAltName=IP:127.0.0.1\nextendedKeyUsage=serverAuth\n')
    openssl('x509', '-req', '-in', 'server.csr', '-CA', 'ca.pem', '-CAkey', 'ca.key',
            '-days', '1', '-extfile', 'extensions', '-out', 'server.pem')
    subprocess.run(['keytool', '-importcert', '-noprompt', '-file', 'ca.pem', '-keystore',
                    'trust.p12', '-storetype', 'PKCS12', '-storepass', 'changeit'],
                   cwd=tmp, check=True, timeout=20)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(tmp / 'server.pem', tmp / 'server.key')
    return context


def curl_trust(tmp):
    flags = subprocess.check_output(['sh', ROOT / 'tools/native-env', 'pkg-config',
                                     '--cflags', '--libs', 'libcurl'], text=True, timeout=15)
    library = tmp / 'trust.so'
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-fPIC', '-shared',
                    Path(__file__).with_name('trust.c'), '-o', library, *shlex.split(flags), '-ldl'],
                   check=True, timeout=15)
    return dict(LD_PRELOAD=str(library), SLEEP_TEST_CA=str(tmp / 'ca.pem'))


class Receiver(BaseHTTPRequestHandler):
    def do_POST(self):
        self.connection.settimeout(5)
        headers = tuple(self.headers.get_all(name) for name in
                        ('Content-Type', 'User-Agent', 'Content-Length', 'Transfer-Encoding'))
        body = self.rfile.read(len(BODY)) if headers[2] == [str(len(BODY))] else None
        self.server.requests.append((self.command, self.path, headers, body))
        status = CASES[self.path][0] if self.path in CASES else 400
        self.send_response(status)
        if status == 307:
            self.send_header('Location', '/unexpected')
        self.send_header('Content-Length', '0')
        self.end_headers()

    do_GET = do_POST


def source_for(directory, port):
    automation = (directory / 'Automation.kt').read_text()
    start = automation.index('    private fun post(')
    end = automation.index('\n    }\n', start) + len('\n    }\n')
    calls = ''.join(f'    println(Automation.send("https://127.0.0.1:{port}{path}"))\n'
                    for path in CASES)
    return ('''package xyz.waozi.sleep
import java.net.URI
import javax.net.ssl.HttpsURLConnection

object Automation {
''' + automation[start:end] + '''
    fun send(target: String): String = post(target,
        AutomationMessage(AutomationEvent.SLEEP_TRACKING_STARTED, 1700000000123L))
}

fun main() {
''' + calls + '}\n')


def verify(label, server, output):
    headers = (['application/json; charset=utf-8'], ['Sleep'], [str(len(BODY))], None)
    expected = [('POST', path, headers, BODY) for path in CASES]
    if server.requests != expected:
        raise AssertionError(f'{label} requests: {server.requests!r}, expected {expected!r}')
    if output != ''.join(message + '\n' for _, message in CASES.values()):
        raise AssertionError(f'{label} results: {output!r}')
    print(label, output, sep='\n', flush=True)
    server.requests.clear()


def compare(directory, tmp, server):
    source = tmp / 'Webhook.kt'
    source.write_text(source_for(directory, server.server_port))
    rules = directory / 'AutomationRules.kt'
    options = f'-Djavax.net.ssl.trustStore="{tmp / "trust.p12"}" -Djavax.net.ssl.trustStorePassword=changeit'
    with tempfile.TemporaryFile() as output, patch.dict(os.environ, JAVA_TOOL_OPTIONS=options):
        run_jvm(source, tmp, output, rules)
        output.seek(0)
        reference = output.read().decode()
    verify('Kotlin/JVM', server, reference)
    image = tmp / 'webhook.zx'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(ROOT / 'build'),
               NO_PROXY='*', no_proxy='*')
    compiler = ROOT / 'build/ziran-compile'
    subprocess.run([compiler, 'source', source, rules, '-o', image], cwd=ROOT,
                   env=env, check=True, timeout=60)
    env.update(curl_trust(tmp))
    actual = subprocess.check_output([compiler, 'run', image], cwd=ROOT, env=env,
                                     text=True, timeout=60)
    verify('ZX', server, actual)
    if actual != reference:
        raise AssertionError('ZX and Kotlin/JVM results differ')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    directory = parser.parse_args().sleep.resolve() / 'src/main/java/xyz/waozi/sleep'
    with tempfile.TemporaryDirectory(prefix='sleep-https-') as scratch:
        tmp = Path(scratch)
        context = certificates(tmp)
        with ThreadingHTTPServer(('127.0.0.1', 0), Receiver) as server:
            server.socket = context.wrap_socket(server.socket, server_side=True)
            server.requests = []
            thread = threading.Thread(target=server.serve_forever)
            thread.start()
            try:
                compare(directory, tmp, server)
            finally:
                server.shutdown()
                thread.join()


if __name__ == '__main__':
    main()
