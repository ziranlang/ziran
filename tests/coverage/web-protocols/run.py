# /// script
# requires-python = ">=3.11"
# dependencies = ["aioquic==1.3.0", "hypercorn==0.17.3", "websockets==15.0.1"]
# ///
"""Run with uv run tests/coverage/web-protocols/run.py."""

import asyncio, os, subprocess, tempfile, shlex
from pathlib import Path
from hypercorn.config import Config
from hypercorn.asyncio.run import worker_serve
from hypercorn.utils import wrap_app
from websockets.asyncio.server import serve

here = Path(__file__).resolve().parent
root = here.parents[2]
seen = []


async def app(scope, receive, send):
    if scope["type"] == "lifespan":
        while True:
            msg = await receive()
            await send({"type": msg["type"] + ".complete"})
            if msg["type"] == "lifespan.shutdown":
                return
    await receive()
    path = scope["path"]
    seen.append(path)
    headers = dict(scope["headers"])
    status = 200
    extra = []
    body = scope["http_version"].encode()
    if path == "/redirect":
        status = 302
        extra = [(b"location", b"/target")]
    if path == "/cookie":
        extra = [(b"set-cookie", b"sid=7; Path=/")]
        body = b"leaked" if b"cookie" in headers else b"clean"
    if path == "/cache":
        extra = [(b"etag", b'"v1"')]
        body = b"cached"
        if headers.get(b"if-none-match") == b'"v1"':
            status = 304
            body = b""
    if path == "/sse":
        extra = [(b"content-type", b"text/event-stream")]
        body = "\ufeff: hello\r\nid: 7\rretry: 42\nretry: -1\nevent: note\ndata: é\r\ndata: ok\n\nid: bad\x00id\ndata:\n\ndata: incomplete".encode()
    await send({"type": "http.response.start", "status": status, "headers": extra})
    await send({"type": "http.response.body", "body": body})


async def echo(ws):
    async for msg in ws:
        await ws.send(msg)
    seen.append(("close", ws.close_code))


async def proxy(reader, writer):
    line = await reader.readline()
    await reader.readuntil(b"\r\n\r\n")
    seen.append(line)
    writer.write(
        b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nproxy"
    )
    await writer.drain()
    writer.close()


async def run(tmp):
    exe = tmp / "probe"
    cert = tmp / "cert.pem"
    key = tmp / "key.pem"
    flags = subprocess.run(
        ["pkg-config", "--cflags", "--libs", "libcurl"], capture_output=True, text=True
    )
    if flags.returncode:
        include = next(
            Path("/nix/store").glob("*-curl-*-dev/include/curl/curl.h")
        ).parents[1]
        args = ["-I", include, "-l:libcurl.so.4"]
    else:
        args = shlex.split(flags.stdout)
    subprocess.run(
        [
            "cc",
            "-std=c99",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I",
            root / "modules",
            here / "probe.c",
            "-o",
            exe,
            *args,
        ],
        check=True,
    )
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "ec",
            "-pkeyopt",
            "ec_paramgen_curve:prime256v1",
            "-nodes",
            "-days",
            "1",
            "-subj",
            "/CN=localhost",
            "-addext",
            "subjectAltName=DNS:localhost",
            "-keyout",
            key,
            "-out",
            cert,
        ],
        check=True,
    )
    cfg = Config()
    cfg.certfile = str(cert)
    cfg.keyfile = str(key)
    cfg.bind = ["127.0.0.1:0"]
    cfg.insecure_bind = ["127.0.0.1:0"]
    cfg.quic_bind = ["127.0.0.1:0"]
    cfg.errorlog = None
    sockets = cfg.create_sockets()
    stop = asyncio.Event()

    def port(group):
        return group[0].getsockname()[1]

    http = f"http://127.0.0.1:{port(sockets.insecure_sockets)}"
    tls = f"https://localhost:{port(sockets.secure_sockets)}"
    quic = f"https://localhost:{port(sockets.quic_sockets)}"
    task = asyncio.create_task(
        worker_serve(
            wrap_app(app, cfg.wsgi_max_body_size, "asgi"),
            cfg,
            sockets=sockets,
            shutdown_trigger=stop.wait,
        )
    )

    async def check(mode, url, expected="-", ca="-", via=None):
        env = {k: v for k, v in os.environ.items() if not k.lower().endswith("_proxy")}
        if via:
            env["http_proxy"] = via
        proc = await asyncio.create_subprocess_exec(
            exe, mode, url, ca, expected, env=env, cwd=tmp
        )
        if await proc.wait():
            raise RuntimeError(mode + " " + url)
        print("PASS", mode, url.split(":")[0], flush=True)

    try:
        async with (
            await asyncio.start_server(proxy, "127.0.0.1", 0) as proxy_server,
            serve(echo, "127.0.0.1", 0) as websocket,
        ):
            via = f"http://127.0.0.1:{port(proxy_server.sockets)}"
            for _ in range(100):
                if task.done():
                    await task
                try:
                    _, writer = await asyncio.open_connection(
                        "127.0.0.1", port(sockets.insecure_sockets)
                    )
                    writer.close()
                    break
                except ConnectionRefusedError:
                    await asyncio.sleep(0.01)
            await check("h1", http, "1.1")
            await check("h2", tls, "2", cert)
            await check("h3", quic, "3", cert)
            await check("reject", tls)
            await check("reject", tls.replace("localhost", "127.0.0.1"), ca=cert)
            await check("cookie", http + "/cookie", "clean")
            await check("cache", http + "/cache", "cached")
            await check("redirect", http + "/redirect")
            assert "/target" not in seen
            await check("proxy", http + "/proxy", "proxy", via=via)
            assert seen[-1] == f"GET {http}/proxy HTTP/1.1\r\n".encode()
            await check("local", http + "/local", "1.1", via=via)
            assert seen[-1] == "/local"
            await check("sse", http + "/sse")
            await check("ws", f"ws://127.0.0.1:{port(websocket.sockets)}")
        assert ("close", 1000) in seen
    finally:
        stop.set()
        await task


with tempfile.TemporaryDirectory() as folder:
    asyncio.run(run(Path(folder)))
