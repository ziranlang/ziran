#!/usr/bin/env python3
"""Raising a module on a miniature SDK whose repositories have real origins."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ALIGN = Path(__file__).resolve().parents[1] / "align.py"
for role in ("AUTHOR", "COMMITTER"):
    os.environ["GIT_%s_NAME" % role] = "t"
    os.environ["GIT_%s_EMAIL" % role] = "t@t"


def git(directory, *args):
    return subprocess.check_output(["git", "-C", str(directory), *args], text=True,
                                   stderr=subprocess.STDOUT).strip()


def align(sdk, *args):
    result = subprocess.run([sys.executable, "-B", str(ALIGN), *args, "--root", str(sdk)],
                            capture_output=True, text=True)
    return result.returncode, result.stdout + result.stderr


def commit(path, message):
    git(path, "add", "-A")
    git(path, "commit", "-q", "-m", message)
    return git(path, "rev-parse", "HEAD")


def repository(path, files):
    path.mkdir(parents=True)
    origin = path.parent / (path.name + ".git") if path.name != "sdk" else path.parent / "sdk.git"
    if path.parent.name == "modules":
        origin = path.parents[2] / "origins" / path.name
    git(path.parent, "init", "-q", "--bare", "-b", "master", str(origin))
    git(path, "init", "-q", "-b", "master")
    git(path, "remote", "add", "origin", str(origin))
    for name, text in files.items():
        (path / name).parent.mkdir(parents=True, exist_ok=True)
        (path / name).write_text(text)
    first = commit(path, "init")
    git(path, "push", "-q", "origin", "HEAD:master")
    git(path, "fetch", "-q")
    return first


def package(name, dependencies):
    return {"zx-package.json": json.dumps({"format": 1, "name": name, "entries": {},
                                           "dependencies": dependencies}, indent=2) + "\n",
            "code.c": "int one;\n"}


def pins(path):
    return json.loads(git(path, "show", "origin/master:zx-package.json"))["dependencies"]


ZIRAN = '''#!/usr/bin/env python3
import json, re, sys
if sys.argv[1] == "update":
    names = re.findall('"(t/.+)" = "([0-9a-f]{40})"', open("ziran.toml").read())
    links = set(re.findall('"(t/.+)" = "/', open("ziran.local.toml").read()))
    if links != {"t/top", "t/mid", "t/base"}:
        sys.exit("wrong links: %s" % sorted(links))
    json.dump({"packages": {n: {"commit": c} if '"%s" = "../' % n in open("ziran.toml").read() else {"local": True}
                            for n, c in names}}, open("ziran.lock", "w"))
elif open("app.ts").read() == "wrong":
    sys.exit("app.ts:1:1: wrong")
'''

with tempfile.TemporaryDirectory(prefix="ziran-raise-") as directory:
    work = Path(directory)
    sdk, modules = work / "sdk", work / "sdk/modules"
    (work / "origins").mkdir()
    base = repository(modules / "base", package("t/base", {}))
    mid = repository(modules / "mid", package("t/mid", {"t/base": base}))
    top = repository(modules / "top", package("t/top", {"t/mid": mid, "t/base": base}))
    side = repository(modules / "side", package("t/side", {}))
    header = "#define zxv_known __zxv_known\n"
    include = "frontends/c99/include"
    compiler = repository(sdk / "src/compiler", {include + "/ziran_value.h": header})
    origin = work / "sdk.git"
    git(work, "init", "-q", "--bare", "-b", "master", str(origin))
    git(sdk, "init", "-q", "-b", "master")
    git(sdk, "remote", "add", "origin", str(origin))
    (modules / "versions.json").write_text(json.dumps(dict(base=base, mid=mid, top=top, side=side)))
    (sdk / ".gitignore").write_text("/modules/*/\n")
    git(sdk, "add", "modules/versions.json", ".gitignore")
    git(sdk, "update-index", "--add", "--cacheinfo", "160000,%s,src/compiler" % compiler)
    git(sdk, "commit", "-q", "-m", "sdk")
    git(sdk, "push", "-q", "origin", "HEAD:master")
    app = work / "app"
    toml = '[package]\nentry = "app.ts"\n\n[dependencies]\n"t/top" = "%s"\n\n[sources]\n"t/top" = "../top"\n'
    repository(app, {**package("w/app", {"t/top": top}), "app.ts": "", "ziran.toml": toml % top,
                     "ziran.lock": "{}\n", ".gitignore": "ziran.local.toml\n"})
    (app / "ziran.local.toml").write_text("# mine\n")
    ziran = work / "ziran"
    ziran.write_text(ZIRAN)
    ziran.chmod(0o755)

    # A commit that nobody pushed is not raised, and nothing is written.
    (modules / "base/code.c").write_text("int two;\n")
    commit(modules / "base", "two")
    code, text = align(sdk, "raise", "base")
    assert code == 1 and "not on origin/master" in text, text
    git(modules / "base", "push", "-q", "origin", "HEAD:master")

    # Edits in a manifest stop the wave before it starts.
    manifest = modules / "top/zx-package.json"
    kept = manifest.read_text()
    manifest.write_text(kept + "\n")
    code, text = align(sdk, "raise", "base")
    assert code == 1 and "uncommitted edits in zx-package.json" in text, text
    assert pins(modules / "mid")["t/base"] == base
    manifest.write_text(kept)

    # So do edits that would keep a checkout from moving to origin/master.
    git(modules / "top", "commit", "-q", "--allow-empty", "-m", "same")
    (modules / "top/code.c").write_text("int three;\n")
    commit(modules / "top", "three")
    git(modules / "top", "push", "-q", "origin", "HEAD:master")
    git(modules / "top", "reset", "-q", "--soft", top)
    git(modules / "top", "reset", "-q")
    (modules / "top/code.c").write_text("int mine;\n")
    code, text = align(sdk, "raise", "base")
    assert code == 1 and "that origin/master also changed: code.c" in text, text
    assert pins(modules / "mid")["t/base"] == base
    (modules / "top/code.c").write_text("int one;\n")

    code, text = align(sdk, "raise", "base", "--dry-run")
    assert code == 0 and "would raise: base, mid, top" in text, text

    # Other edits stay as they are; a refused push of the SDK is continued.
    (modules / "mid/code.c").write_text("int mine;\n")
    hook = origin / "hooks/pre-receive"
    hook.write_text("#!/bin/sh\nexit 1\n")
    hook.chmod(0o755)
    before = git(sdk, "rev-parse", "HEAD")
    code, text = align(sdk, "raise", "base")
    assert code == 1 and "run the same command again" in text, text
    assert git(sdk, "rev-parse", "HEAD") == before
    hook.unlink()
    code, text = align(sdk, "raise", "base", "--app", str(app), "--ziran", str(ziran))
    assert code == 0, text
    heads = {name: git(modules / name, "rev-parse", "HEAD") for name in ("base", "mid", "top", "side")}
    assert pins(modules / "mid") == {"t/base": heads["base"]}
    assert pins(modules / "top") == {"t/mid": heads["mid"], "t/base": heads["base"]}
    assert heads["side"] == side
    assert git(modules / "mid", "status", "--porcelain") == "M code.c"
    assert git(modules / "top", "rev-list", "--count", "HEAD") == "4"
    assert git(sdk, "rev-parse", "HEAD") == git(origin, "rev-parse", "master") != before
    assert align(sdk, "check")[0] == 0
    assert pins(app) == {"t/top": heads["top"]}
    assert git(app, "show", "origin/master:ziran.toml") + "\n" == toml % heads["top"]
    assert (app / "ziran.local.toml").read_text() == "# mine\n"
    assert not git(app, "status", "--porcelain")

    # An app that is no package has no zx-package.json.
    plain = work / "plain"
    repository(plain, {"app.ts": "", "ziran.toml": toml % top, "ziran.lock": "{}\n",
                       ".gitignore": "ziran.local.toml\n"})
    code, text = align(sdk, "raise", "--app", str(plain), "--ziran", str(ziran))
    assert code == 0 and "app plain " in text, text
    assert git(plain, "show", "origin/master:ziran.toml") + "\n" == toml % heads["top"]
    assert not (plain / "zx-package.json").exists() and not git(plain, "status", "--porcelain")

    # A lock that works only beside the linked checkouts is neither made nor passed.
    assert align(sdk, "check", "--app", str(app))[0] == 0
    good = git(app, "rev-parse", "HEAD")
    for name in ("ziran.toml", "zx-package.json"):
        (app / name).write_text((app / name).read_text().replace(heads["top"], "latest"))
        commit(app, "any version")
        code, text = align(sdk, "check", "--app", str(app))
        assert code == 1 and 'app: "latest" is no exact version: ' in text and "t/top in " + name in text, text
    for name in ("ziran.toml", "zx-package.json"):
        (app / name).write_text(git(app, "show", good + ":" + name) + "\n")
    (app / "ziran.toml").write_text((toml % heads["top"]).replace('"t/top" = "../top"\n', ""))
    commit(app, "no sources")
    git(app, "push", "-q", "origin", "HEAD:master")
    without = git(app, "rev-parse", "HEAD")
    code, text = align(sdk, "raise", "--app", str(app), "--ziran", str(ziran))
    assert code == 1 and "missing in [sources] of ziran.toml: t/top" in text, text
    assert git(app, "rev-parse", "HEAD") == without and not git(app, "status", "--porcelain")
    (app / "ziran.lock").write_text(json.dumps({"packages": {"t/top": {"local": True}}}))
    commit(app, "local lock")
    code, text = align(sdk, "check", "--app", str(app))
    assert code == 1 and "only on this computer: t/top" in text, text
    for name in ("ziran.toml", "ziran.lock"):
        (app / name).write_text(git(app, "show", good + ":" + name) + "\n")
    commit(app, "good again")
    git(app, "push", "-q", "origin", "HEAD:master")

    # A failed check of an app leaves its files as they were.
    (modules / "side/code.c").write_text("int two;\n")
    commit(modules / "side", "two")
    git(modules / "side", "push", "-q", "origin", "HEAD:master")
    (modules / "top/code.c").write_text("int two;\n")
    commit(modules / "top", "two")
    git(modules / "top", "push", "-q", "origin", "HEAD:master")
    (app / "app.ts").write_text("wrong")
    commit(app, "wrong")
    git(app, "push", "-q", "origin", "HEAD:master")
    code, text = align(sdk, "raise", "side", "--app", str(app), "--ziran", str(ziran))
    assert code == 1 and "the apps need modules at the SDK's commit; not there: top" in text, text
    # A module that the app doesn't reach may be away from the SDK's commit.
    (modules / "side/code.c").write_text("int three;\n")
    commit(modules / "side", "three")
    git(modules / "side", "push", "-q", "origin", "HEAD:master")
    code, text = align(sdk, "raise", "top", "--app", str(app), "--ziran", str(ziran))
    assert code == 1 and "ziran check failed: app.ts:1:1" in text, text
    assert align(sdk, "raise", "side")[0] == 0
    assert not git(app, "status", "--porcelain")
    assert (app / "ziran.local.toml").read_text() == "# mine\n"

    # A checkout that is only behind the SDK moves to its commit.
    side = git(modules / "side", "rev-parse", "HEAD")
    git(modules / "side", "reset", "-q", "--soft", "HEAD~1")
    git(modules / "side", "reset", "-q")
    (modules / "side/code.c").write_text("int two;\n")
    code, text = align(sdk, "raise", "--app", str(app), "--ziran", str(ziran))
    assert code == 1 and "ziran check failed: app.ts:1:1" in text, text
    assert git(modules / "side", "rev-parse", "HEAD") == side

    # A module that calls what only a newer compiler knows waits for that compiler.
    (modules / "side/code.c").write_text("#define zxv_own 1\nint a = zxv_known(zxv_own) + zxv_new(1);\n")
    commit(modules / "side", "new operation")
    git(modules / "side", "push", "-q", "origin", "HEAD:master")
    tip = git(sdk, "rev-parse", "HEAD")
    code, text = align(sdk, "raise", "side")
    assert code == 1 and "does not know zxv_new in modules/side; pin" in text, text
    assert git(sdk, "rev-parse", "HEAD") == tip
    (sdk / "src/compiler" / include / "ziran_value.h").write_text(header + "#define zxv_new __zxv_new\n")
    newer = commit(sdk / "src/compiler", "new operation")
    git(sdk, "update-index", "--cacheinfo", "160000,%s,src/compiler" % newer)
    git(sdk, "commit", "-q", "-m", "compiler")
    git(sdk, "push", "-q", "origin", "HEAD:master")
    assert align(sdk, "raise", "side")[0] == 0

    # A module that comes to need one above it stops the raise before any push.
    tip = git(sdk, "rev-parse", "HEAD")
    edits = git(modules / "mid", "status", "--porcelain")
    data = json.loads((modules / "base/zx-package.json").read_text())
    data["dependencies"]["t/top"] = "0" * 40
    (modules / "base/zx-package.json").write_text(json.dumps(data, indent=2) + "\n")
    commit(modules / "base", "needs top")
    git(modules / "base", "push", "-q", "origin", "HEAD:master")
    code, text = align(sdk, "raise", "base")
    assert code == 1 and "pin cycle: t/base -> t/" in text, text
    assert git(sdk, "rev-parse", "HEAD") == tip
    assert git(modules / "mid", "status", "--porcelain") == edits

    # check reads the commit that a push sends.
    assert align(sdk, "check", "--commit", before)[0] == 0

print("PASS: raise pins modules and apps in order, keeps other edits, refuses unpushed commits "
      "or newer operations, and continues after a refused push")
