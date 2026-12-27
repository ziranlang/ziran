#!/usr/bin/env python3
"""End-to-end browser test for the shared installed-application store.

Builds nothing: run the build commands from tools/apps/README.md first, then
point this script at the assembled site. Two consumers and the installer
share one origin, so the Cache Storage registry, its atomic pointer flip and
the "ziran-apps" BroadcastChannel are exercised like a real deployment: the
consumers start unavailable, one installer upgrade reaches the other pages
without a reload, tampered bytes report unavailable, and downgrade, conflict
and API mismatches are rejected or reported unavailable.
"""
import argparse
import base64
import hashlib
import json
from contextlib import contextmanager
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sys
import threading

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "../../waozi/dew/tests"))

from browser import Browser  # noqa: E402


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *args, site, **kwargs):
        self.site = site
        super().__init__(*args, directory=str(site), **kwargs)

    def log_message(self, *unused):
        pass


@contextmanager
def local_site(site):
    server = ThreadingHTTPServer(("127.0.0.1", 0), partial(Handler, site=site.resolve()))
    worker = threading.Thread(target=server.serve_forever)
    worker.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}"
    finally:
        server.shutdown()
        server.server_close()
        worker.join()


COLLECTOR = """
window.__lines = [];
for (const method of ['log', 'info', 'warn', 'error']) {
  const original = console[method].bind(console);
  console[method] = (...parts) => {
    window.__lines.push(parts.join(' '));
    original(...parts);
  };
}
"""


def artifact(data):
    return {
        "base64": base64.b64encode(data).decode(),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def metadata_payload(record, payload):
    return {
        "id": "greeting",
        "api": record["api"],
        "sequence": record["sequence"],
        "artifact": "artifact.zx",
        "sha256": payload["sha256"],
    }


def install_expression(prefix, record, payload):
    return (
        prefix
        + ".install("
        + json.dumps(metadata_payload(record, payload))
        + ", "
        + json.dumps(payload["base64"])
        + ")"
    )


NAMESPACE = "(async () => { const mod = await import('/probe.js'); "
NAMESPACE_END = " })()"


def greeting_call(api=1):
    request = "JSON.stringify({id: 'greeting', api: " + str(api) + ", request: 'greet'})"
    return NAMESPACE + "return mod.appsServiceCall(" + request + ");" + NAMESPACE_END


def console_text(browser):
    return browser.evaluate("window.__lines.join('|')") or ""


def label_text(browser):
    return browser.evaluate('document.querySelector("body label")?.textContent') or ""


def wait_view(browser, consumer):
    browser.wait(
        lambda: browser.evaluate('!!document.querySelector("body label")'),
        15,
        f"{consumer} view",
    )


def check_unavailable(browser, origin, consumer, name):
    browser.navigate(f"{origin}/{consumer}/")
    wait_view(browser, consumer)
    label = label_text(browser)
    assert "unavailable" in label, f"{consumer} label before install: {label}"
    lines = console_text(browser)
    assert f"INSTALLED:{name}:unavailable" in lines, lines
    assert "ziran: installed app" not in lines, lines


def check_greeting(browser, origin, consumer, name, revision):
    browser.navigate(f"{origin}/{consumer}/")
    wait_view(browser, consumer)
    label = label_text(browser)
    assert f"Hello from greeting {revision}" in label, label
    assert f"{name} heard:" in label, label
    lines = console_text(browser)
    assert f"INSTALLED:{name}:api 1" in lines, lines


def install_via_installer(browser, origin, record, payload):
    browser.navigate(f"{origin}/installer/")
    browser.wait(
        lambda: browser.evaluate("!!window.zxApps"),
        15,
        "installer api",
    )
    listed = browser.evaluate("window.zxApps.list()")
    assert listed == [], listed
    browser.evaluate(
        install_expression("window.zxApps", record, payload), await_promise=True
    )
    listed = browser.evaluate("window.zxApps.list()")
    assert len(listed) == 1 and listed[0]["id"] == "greeting", listed
    assert listed[0]["sequence"] == record["sequence"], listed
    assert listed[0]["api"] == record["api"], listed


def live_namespace_reply(browser, api=1):
    return browser.evaluate(greeting_call(api), await_promise=True)


def upgrade_live(browser, origin, record, payload):
    browser.navigate(f"{origin}/consumer-b/")
    wait_view(browser, "consumer-b")
    assert "greeting v1" in label_text(browser), label_text(browser)
    assert live_namespace_reply(browser) == "Hello from greeting v1"
    browser.evaluate(
        "(() => { const frame = document.createElement('iframe');"
        " frame.src = '/installer/'; frame.id = 'installer';"
        " document.body.append(frame); })()"
    )
    browser.wait(
        lambda: browser.evaluate(
            "!!document.getElementById('installer').contentWindow.zxApps"
        ),
        20,
        "installer frame",
    )
    browser.evaluate(
        install_expression(
            "document.getElementById('installer').contentWindow.zxApps",
            record,
            payload,
        ),
        await_promise=True,
    )
    browser.wait(
        lambda: live_namespace_reply(browser) == "Hello from greeting v2",
        20,
        "live upgrade through the shared store",
    )
    assert "greeting v1" in label_text(browser), "the page must not reload"
    lines = console_text(browser)
    assert "ziran: installed app" not in lines, lines


TAMPER = (
    NAMESPACE
    + "await mod.refreshInstalledApps();"
    + "return mod.appsServiceCall("
    + "JSON.stringify({id: 'greeting', api: 1, request: 'greet'}));"
    + NAMESPACE_END
)


def tamper_and_recover(browser, origin, record, payload):
    browser.evaluate(
        "(async () => { const cache = await caches.open('ziran-apps');"
        " await cache.put('/__ziran-apps/greeting/revisions/2/artifact.zx',"
        " new Response(new Uint8Array([1, 2, 3]))); })()",
        await_promise=True,
    )
    reply = browser.evaluate(TAMPER, await_promise=True)
    assert reply is None, reply
    lines = console_text(browser)
    assert "artifact does not match the recorded digest" in lines, lines
    browser.navigate(f"{origin}/consumer-b/")
    wait_view(browser, "consumer-b")
    assert "unavailable" in label_text(browser), label_text(browser)
    browser.evaluate(
        "(async () => { const cache = await caches.open('ziran-apps');"
        " await cache.delete('/__ziran-apps/greeting/revisions/2/artifact.zx');"
        " await cache.delete('/__ziran-apps/greeting/current'); })()",
        await_promise=True,
    )
    browser.evaluate(
        NAMESPACE
        + "await mod.installBrowserApp("
        + json.dumps(metadata_payload(record, payload))
        + ", "
        + json.dumps(payload["base64"])
        + ");"
        + NAMESPACE_END,
        await_promise=True,
    )
    assert live_namespace_reply(browser) == "Hello from greeting v2", live_namespace_reply(browser)


def rejection(browser, record, payload):
    try:
        browser.evaluate(
            NAMESPACE
            + "await mod.installBrowserApp("
            + json.dumps(metadata_payload(record, payload))
            + ", "
            + json.dumps(payload["base64"])
            + ");"
            + NAMESPACE_END,
            await_promise=True,
        )
    except RuntimeError as error:
        return str(error)
    return ""


def guard_rejections(browser, record1, v1, record2, v2):
    for offset in (3, 4, 8, 12):
        damaged = bytearray(base64.b64decode(v2["base64"]))
        damaged[offset] ^= 1
        record = dict(record2, sequence=record2["sequence"] + 1)
        message = rejection(browser, record, artifact(damaged))
        assert "not a current ZX image" in message, (offset, message)
        assert "Update the app" in message, (offset, message)
    assert live_namespace_reply(browser) == "Hello from greeting v2"
    downgrade = rejection(browser, record1, v1)
    assert "downgrade rejected" in downgrade, downgrade
    conflict = rejection(browser, {"api": 1, "sequence": 2}, v1)
    assert "conflict" in conflict, conflict
    assert live_namespace_reply(browser, api=2) is None, "api mismatch must be unavailable"
    lines = console_text(browser)
    assert "installation metadata does not match the request" in lines, lines


def competing_revisions(browser, v1, v2):
    record = {"api": 1, "sequence": 3}
    first = install_expression("installer", record, v1)
    second = install_expression("otherInstaller", record, v2)
    browser.evaluate(
        "(() => { const frame = document.createElement('iframe');"
        "frame.id = 'competing-installer'; frame.src = '/installer/';"
        "document.body.append(frame); })()"
    )
    browser.wait(
        lambda: browser.evaluate(
            "!!document.getElementById('competing-installer').contentWindow.zxApps"
        ),
        15,
        "competing installer API",
    )
    result = browser.evaluate(
        NAMESPACE
        + "const installer = {install: mod.installBrowserApp};"
        + "const otherInstaller = document.getElementById('competing-installer').contentWindow.zxApps;"
        + f"const results = await Promise.allSettled([{first}, {second}]);"
        + "await mod.refreshInstalledApps();"
        + "return {states: results.map(result => result.status),"
        + " reason: String(results.find(result => result.status === 'rejected')?.reason),"
        + " current: mod.installedApps()[0]};"
        + NAMESPACE_END,
        await_promise=True,
    )
    assert sorted(result["states"]) == ["fulfilled", "rejected"], result
    assert "conflict" in result["reason"], result
    assert result["current"]["sequence"] == 3, result
    winner = v1 if result["states"][0] == "fulfilled" else v2
    assert result["current"]["sha256"] == winner["sha256"], result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("site", nargs="?", default=str(REPO / "tools/apps/build/site"))
    parser.add_argument(
        "--v1",
        default=str(REPO / "tools/apps/build/apps/greeting-v1/greeting.zx"),
    )
    parser.add_argument(
        "--v2",
        default=str(REPO / "tools/apps/build/apps/greeting-v2/greeting.zx"),
    )
    args = parser.parse_args()
    site = Path(args.site).resolve()
    for entry in ("consumer-a/index.js", "consumer-b/index.js", "installer/index.html", "probe.js"):
        if not (site / entry).is_file():
            sys.exit(f"missing {site / entry}: build the test site first")
    v1 = artifact(Path(args.v1).read_bytes())
    v2 = artifact(Path(args.v2).read_bytes())
    record1 = {"api": 1, "sequence": 1}
    record2 = {"api": 1, "sequence": 2}
    with local_site(site) as origin, Browser() as browser:
        browser.inject(COLLECTOR)
        check_unavailable(browser, origin, "consumer-a", "Consumer A")
        check_unavailable(browser, origin, "consumer-b", "Consumer B")
        install_via_installer(browser, origin, record1, v1)
        check_greeting(browser, origin, "consumer-a", "Consumer A", "v1")
        check_greeting(browser, origin, "consumer-b", "Consumer B", "v1")
        upgrade_live(browser, origin, record2, v2)
        check_greeting(browser, origin, "consumer-a", "Consumer A", "v2")
        check_greeting(browser, origin, "consumer-b", "Consumer B", "v2")
        tamper_and_recover(browser, origin, record2, v2)
        guard_rejections(browser, record1, v1, record2, v2)
        competing_revisions(browser, v1, v2)
    print("e2e: installed-application store checks passed")


if __name__ == "__main__":
    main()
