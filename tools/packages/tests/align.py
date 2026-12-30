#!/usr/bin/env python3
"""Sibling pin audit and rewrite on a miniature SDK of real Git repositories."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import align


def git(directory, *args):
    return subprocess.check_output(["git", "-C", str(directory), *args], text=True,
                                   stderr=subprocess.STDOUT).strip()


def commit(directory, message):
    git(directory, "add", "-A")
    git(directory, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", message)
    return git(directory, "rev-parse", "HEAD")


def cohort(sdk, message):
    """Commit the SDK index exactly as link() staged it."""
    git(sdk, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", message)


def module(sdk, name, dependencies, compact=False):
    path = sdk / "modules" / name
    path.mkdir(parents=True)
    git(path, "init", "-q", "-b", "master")
    write(path, dependencies, name, compact)
    return path, commit(path, "init " + name)


def write(path, dependencies, name=None, compact=False):
    name = name or path.name
    data = {"format": 1, "name": "t/" + name, "entries": {}, "dependencies": dependencies}
    text = json.dumps(data, separators=(",", ":")) if compact else json.dumps(data, indent=2)
    (path / "zx-package.json").write_text(text + "\n")


def link(sdk, name, sha):
    git(sdk, "update-index", "--add", "--cacheinfo", "160000,%s,modules/%s" % (sha, name))


def plan_of(sdk):
    modules = align.load(str(sdk))
    return modules, align.plan(modules)


def expect_error(callable_, text):
    try:
        callable_()
    except align.AlignError as error:
        assert text in str(error), error
        return
    raise AssertionError("expected an AlignError containing %r" % text)


with tempfile.TemporaryDirectory(prefix="ziran-align-") as directory:
    sdk = Path(directory) / "sdk"
    sdk.mkdir()
    git(sdk, "init", "-q", "-b", "master")
    compiler = sdk / "src/compiler"
    (compiler / "frontends/c99/include").mkdir(parents=True)
    (compiler / "frontends/c99/include/ziran_value.h").write_text("")
    git(compiler, "init", "-q", "-b", "master")
    git(sdk, "update-index", "--add", "--cacheinfo",
        "160000,%s,src/compiler" % commit(compiler, "init compiler"))
    base, base0 = module(sdk, "base", {})
    (base / "note.txt").write_text("moved")
    base1 = commit(base, "base moves")
    mid, mid0 = module(sdk, "mid", {"t/base": base0})
    top, top0 = module(sdk, "top", {"t/mid": mid0, "t/base": base0}, compact=True)
    loose, loose0 = module(sdk, "loose", {"t/base": "latest"})
    for name, sha in (("base", base1), ("mid", mid0), ("top", top0), ("loose", loose0)):
        link(sdk, name, sha)
    cohort(sdk, "cohort")

    # The audit reads committed bytes; the closure includes parents of wrong modules.
    modules, result = plan_of(sdk)
    assert result["kinds"] == {"bare": 3, "latest": 1, "qualified": 0, "other": 0}, result["kinds"]
    assert sorted(result["wrong"]) == ["t/mid", "t/top"], result["wrong"]
    assert result["closure"] == {"t/mid", "t/top"}, result["closure"]
    assert align.main(["check", "--root", str(sdk)]) == 1
    # Layers: top waits until mid, which it pins, has its final commit.
    assert sorted(result["ready"]) == ["t/mid"], result["ready"]
    expect_error(lambda: align.rewrite(str(sdk), ["top"]), "not ready")

    # rewrite edits only the manifest, stages and commits nothing; a changed checkout is refused.
    align.rewrite(str(sdk), ["mid"])
    assert json.loads((mid / "zx-package.json").read_text())["dependencies"]["t/base"] == base1
    assert git(mid, "rev-parse", "HEAD") == mid0
    assert git(mid, "diff", "--cached", "--name-only") == ""
    expect_error(lambda: align.rewrite(str(sdk), ["mid"]), "not ready")
    git(mid, "add", "zx-package.json")
    git(mid, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "mid aligned")
    mid1 = git(mid, "rev-parse", "HEAD")
    link(sdk, "mid", mid1)
    cohort(sdk, "mid aligned")

    # The next layer: top takes both pins at once and keeps its compact formatting.
    modules, result = plan_of(sdk)
    assert sorted(result["ready"]) == ["t/top"], result["ready"]
    align.rewrite(str(sdk), ["top"])
    compact = (top / "zx-package.json").read_text()
    assert '"t/base":"%s"' % base1 in compact and '"t/mid":"%s"' % mid1 in compact, compact
    git(top, "add", "zx-package.json")
    git(top, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "top aligned")
    link(sdk, "top", git(top, "rev-parse", "HEAD"))
    cohort(sdk, "top aligned")
    modules, result = plan_of(sdk)
    assert not result["wrong"], result["wrong"]
    assert align.main(["check", "--root", str(sdk)]) == 0

    # An unsettled sibling blocks its whole downstream closure.
    (base / "note.txt").write_text("ahead")
    commit(base, "base ahead")
    write(mid, {"t/base": base0})
    link(sdk, "mid", commit(mid, "mid pins old base"))
    cohort(sdk, "mid pins old base")
    modules, result = plan_of(sdk)
    assert "t/mid" in result["blocked"] and "t/top" in result["blocked"], result["blocked"]
    assert not result["ready"], result["ready"]
    expect_error(lambda: align.rewrite(str(sdk), ["mid"]), "not ready")

    # Keep both historical compiler layouts readable, even with a newer C99 checkout.
    legacy = git(sdk, "rev-parse", "HEAD")
    frontend = compiler / "frontends/c99"
    git(compiler, "rm", "--cached", "-r", "frontends/c99")
    git(frontend, "init", "-q", "-b", "master")
    header = frontend / "include/ziran_value.h"
    header.write_text("void zxv_pinned(void);")
    commit(frontend, "frontend")
    git(sdk, "update-index", "--cacheinfo", "160000,%s,src/compiler" % commit(compiler, "split"))
    cohort(sdk, "split compiler")
    header.write_text("")
    commit(frontend, "newer checkout")
    (loose / "use.c").write_text("void use(void) { zxv_pinned(); }")
    calls = {"t/loose": commit(loose, "use pinned operation")}
    align.refuse_newer_operations(sdk, "HEAD", modules, calls)
    expect_error(lambda: align.refuse_newer_operations(sdk, legacy, modules, calls), "zxv_pinned")

    # Missing ziran siblings, self pins and cycles are named errors.
    write(loose, {"t/absent": base0})
    link(sdk, "loose", commit(loose, "missing"))
    cohort(sdk, "missing sibling")
    expect_error(lambda: plan_of(sdk), "not an SDK module")
    write(loose, {"t/loose": loose0})
    link(sdk, "loose", commit(loose, "self"))
    cohort(sdk, "self pin")
    expect_error(lambda: plan_of(sdk), "pins itself")
    write(loose, {"t/top": top0})
    link(sdk, "loose", commit(loose, "loose needs top"))
    git(base, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty",
        "-m", "noop")
    write(base, {"t/loose": loose0})
    link(sdk, "base", commit(base, "base needs loose"))
    cohort(sdk, "cycle")
    expect_error(lambda: plan_of(sdk), "cycle")

# Two independent roots converge at one consumer. Work on one side must
# survive drafts and unrelated SDK commits on the other side.
with tempfile.TemporaryDirectory(prefix="ziran-align-groups-") as directory:
    sdk = Path(directory)
    git(sdk, "init", "-q", "-b", "master")
    for name in ("a", "b"):
        src, old = module(sdk, name, {})
        (src / "note").write_text("new")
        link(sdk, name, commit(src, "move " + name))
        child, pin = module(sdk, name + "1", {"t/" + name: old})
        link(sdk, child.name, pin)
    shared, pin = module(sdk, "shared", {"t/" + child: git(sdk / "modules" / child, "rev-parse", "HEAD")
                                         for child in ("a1", "b1")})
    link(sdk, "shared", pin)
    cohort(sdk, "parallel roots")
    modules, result = plan_of(sdk)
    assert result["groups"] == [["t/a1", "t/b1"], ["t/shared"]]
    expect_error(lambda: align.rewrite(sdk, ["a1", "a1"]), "duplicate")
    draft = sdk / "modules/b1/zx-package.json"
    original = draft.read_text()
    draft.write_text(original + " ")
    assert plan_of(sdk)[1]["groups"] == [["t/a1"]]
    align.rewrite(sdk, ["a1"])
    assert draft.read_text() == original + " "
    link(sdk, "a1", commit(sdk / "modules/a1", "land a1"))
    cohort(sdk, "pin a1")
    draft.write_text(original)
    assert plan_of(sdk)[1]["groups"] == [["t/b1"], ["t/shared"]]
    align.verify_rewrite(sdk, modules, result, "t/b1")
    align.rewrite(sdk, ["b1"])
    link(sdk, "b1", commit(sdk / "modules/b1", "land b1"))
    cohort(sdk, "pin b1")
    modules, result = plan_of(sdk)
    assert result["groups"] == [["t/shared"]] and len(result["ready"]["t/shared"]) == 2
    align.rewrite(sdk, ["shared"])
    pins = json.loads((shared / "zx-package.json").read_text())["dependencies"]
    assert pins == {n: modules[n]["gitlink"] for n in ("t/a1", "t/b1")}
    # A stale SDK gitlink is enough to reject the write even if local HEADs match.
    link(sdk, "b", old)
    cohort(sdk, "change a transitive pin")
    expect_error(lambda: align.verify_rewrite(sdk, modules, result, "t/shared"), "changed since plan")

print("PASS: sibling pins audit committed bytes, block unsettled closures, rewrite ready "
      "manifests in place without staging, and reject missing siblings, self pins and cycles")
