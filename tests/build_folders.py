#!/usr/bin/env python3
"""After many changes a project's folders hold what one fresh build leaves, also after a kill."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

SDK = Path(__file__).resolve().parents[1]
GIT = ["git", "-c", "user.name=test", "-c", "user.email=test@example.org",
       "-c", "init.defaultBranch=master"]


EMCC = (os.environ.get("EMCC") or shutil.which("emcc")
        or str(Path.home() / "emsdk/upstream/emscripten/emcc"))


def start(folder, cache, *args):
    return subprocess.Popen([str(SDK / "ziran"), *args], cwd=folder, text=True,
                            env={**os.environ, "XDG_CACHE_HOME": str(cache),
                                 "ZIRAN_REGISTRY": "http://127.0.0.1:9"},
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def ziran(folder, cache, *args):
    process = start(folder, cache, *args)
    output = process.communicate()[0]
    assert process.returncode == 0, output
    return output


def release(folder, number, extra):
    """Commit version NUMBER of a package; its second file only exists in some versions."""
    folder.mkdir(exist_ok=True)
    (folder / "value.ts").write_text(f"export function value(): number {{ return {number}; }}\n")
    (folder / "extra.txt").unlink(missing_ok=True)
    if extra:
        (folder / "extra.txt").write_text(str(number))
    (folder / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": f"test/{folder.name}", "dependencies": {},
        "entries": {"value": {"source": "value.ts", "kind": "library"}}}))
    if not (folder / ".git").exists():
        subprocess.run([*GIT, "init", "-q"], cwd=folder, check=True)
    for command in (["add", "-A"], ["commit", "-qm", str(number)]):
        subprocess.run([*GIT, *command], cwd=folder, check=True)
    return subprocess.run([*GIT, "rev-parse", "HEAD"], cwd=folder, check=True,
                          capture_output=True, text=True).stdout.strip()


def project(folder, pins):
    folder.mkdir(exist_ok=True)
    (folder / "ziran.toml").write_text(
        '[app]\nid = "test/app"\nsource = "main.ts"\n[dependencies]\n'
        + "".join(f'"test/{name}" = "{commit}"\n' for name, commit in pins.items())
        + "[sources]\n" + "".join(f'"test/{name}" = "../{name}"\n' for name in pins))
    (folder / "main.ts").write_text(
        'import { print } from "ziran";\nimport { value } from "test/one/value";\n'
        "export function main() { print(value()); }\n")


def contents(folder):
    return {path.relative_to(folder).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
            if path.is_file() else None for path in folder.rglob("*")}


def program(folder, text):
    """An app with its own C source, and with a module that is gone in some versions."""
    (folder / "host").mkdir(exist_ok=True)
    (folder / "host/service.json").write_text(json.dumps(
        {"prepare": "answer_prepare", "native": {"sources": ["answer.c"]}}))
    (folder / "host/answer.c").write_text(
        '#include "services.h"\n'
        "static ZxValue answer(ZxRuntime *r, void *c, ZxValue v) {\n"
        f" (void)r; (void)c; (void)v; return zx_number({text}); }}\n"
        "void answer_prepare(ZxRuntime *r, void *host) {\n"
        ' (void)host; zx_register_value_service(r, "answer", answer, 0, 0); }\n')
    with (folder / "ziran.toml").open("a") as manifest:
        manifest.write('[services]\nanswer = "host"\n')
    used = int(text) % 2
    (folder / "more.ts").unlink(missing_ok=True)
    if used:
        (folder / "more.ts").write_text(f"export function more() {{ return {text}; }}\n")
    (folder / "main.ts").write_text(
        'import { print, valueService } from "ziran";\nimport { value } from "test/one/value";\n'
        + ('import { more } from "./more";\n' if used else "")
        + 'const ask = valueService("answer");\nexport function main() { '
        + f"print(value(), ask({{}}), {'more()' if used else text}); }}\n")


def names(folder):
    """The files of a build. The linker names optimized code by its contents."""
    found = sorted(path.relative_to(folder).as_posix() for path in folder.rglob("*")
                   if not path.name.startswith("llvmcache-"))
    return found, len(list(folder.rglob("llvmcache-*")))


BUILD = ("build", "main.ts", "--target", "native", "-o", "build/app")
WEB = ("build", "page.ts", "--target", "web", "-o", "build/web/index")


def page(folder, text):
    (folder / "page.ts").write_text(
        'import { print } from "ziran";\nimport { value } from "test/one/value";\n'
        f"export function main() {{ print(value(), {text}); }}\n")


def web(app, fresh, cache):
    """The same for a web program."""
    os.environ.update(EMCC=EMCC, ZIRAN_WEB_ENGINE="build")
    for text in ("1", "2"):
        page(app, text)
        ziran(app, cache, *WEB)
    for delay in (0.1, 0.3, 0.6):
        page(app, str(delay))
        process = start(app, cache, *WEB)
        time.sleep(delay)
        process.kill()
        process.communicate()
    page(app, "3")
    ziran(app, cache, *WEB)
    page(fresh, "3")
    ziran(fresh, cache, *WEB)



def script(folder, cache, text, more=()):
    """Runs a Python program, which keeps what its launches find out."""
    os.environ["ZIRAN_HOT_CODE"] = "0"  # What it leaves depends on the speed of a launch.
    for name in ("side", *more):
        (folder / f"{name}.py").write_text(f"def value(): return {text}\n")
    (folder / "tool.py").write_text("".join(f"import {name}\n" for name in ("side", *more))
                                    + "print(side.value())\n")
    for _ in range(3):  # The second launch notes the image, the third one nothing.
        assert ziran(folder, cache, "run", "tool.py").split() == [text]
    for name in more:
        (folder / f"{name}.py").unlink()


with tempfile.TemporaryDirectory(prefix="ziran-folders-") as directory:
    work = Path(os.path.realpath(directory))
    cache = work / "cache"
    app = work / "app"
    old = (cache / "ziran/projects" / hashlib.sha256(os.fsencode(app)).hexdigest()
           / "packages/old/test/one")
    old.mkdir(parents=True)
    for number in range(4):
        pins = {"one": release(work / "one", number, number % 2)}
        if number == 1:
            pins["two"] = release(work / "two", number, True)
        project(app, pins)
        ziran(app, cache, "update")
    assert not old.exists(), "the copies of the old layout are still there"
    fresh = work / "fresh"
    project(fresh, pins)
    ziran(fresh, cache, "update")
    assert contents(app / "modules") == contents(fresh / "modules")

    for delay in (0.01, 0.03, 0.05, 0.08, 0.12, 0.2):
        number += 1
        pins["one"] = release(work / "one", number, number % 2)
        project(app, pins)
        process = start(app, cache, "update")
        time.sleep(delay)
        process.kill()
        process.communicate()
    together = [start(app, cache, "update") for _ in range(2)]
    for process in together:
        output = process.communicate()[0]
        assert process.returncode == 0, output
    project(fresh, pins)
    ziran(fresh, cache, "update")
    assert contents(app / "modules") == contents(fresh / "modules")
    assert ziran(app, cache, "run", "main.ts").split() == [str(number)]

    def both(folder, text):
        project(folder, pins)
        program(folder, text)
        ziran(folder, cache, *BUILD)
        wanted = [str(number), text, text]
        assert subprocess.check_output([folder / "build/app"], text=True).split() == wanted
        assert ziran(folder, cache, "run", "main.ts").split() == wanted

    for text in ("10", "11", "12", "13"):
        both(app, text)
    for delay in (0.1, 0.3, 0.6, 1.0):
        program(app, str(14 + int(delay * 10)))
        process = start(app, cache, *BUILD)
        time.sleep(delay)
        process.kill()
        process.communicate()
        before = subprocess.run([app / "build/app"], capture_output=True, text=True)
        assert before.returncode == 0, "a stopped build damaged the last program"
    project(app, pins)
    program(app, "31")
    together = [start(app, cache, *BUILD) for _ in range(2)]
    for process in together:
        output = process.communicate()[0]
        assert process.returncode == 0, output
    both(app, "31")
    both(fresh, "31")
    script(app, cache, "1", more=("older",))
    script(app, cache, "2", more=("old",))
    script(app, cache, "3")
    script(fresh, cache, "3")
    if Path(EMCC).is_file():
        web(app, fresh, cache)
    else:
        print("SKIP the web program: Emscripten is missing")
    left, wanted = names(app / "build"), names(fresh / "build")
    assert left == wanted, (sorted(set(left[0]) ^ set(wanted[0])), left[1], wanted[1])
print("PASS modules/ and build/ hold what one fresh build leaves, after changes, kills and two at once")
