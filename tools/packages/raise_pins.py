"""Raise modules in the SDK together with every module and app that pins them.

Everything is checked before anything is written. Only zx-package.json is
committed in a module, so other edits in its checkout stay as they are. A
module's commit is pushed at once and the SDK's pins at the end; after a
refused push the same command continues where it stopped.
"""

from concurrent.futures import ThreadPoolExecutor
import json
import os
import re
import subprocess
import sys
import tomllib

import align
import sdk_modules

MANIFEST = "zx-package.json"
APP_FILES = ("ziran.toml", MANIFEST, "ziran.lock")
LINKS = "ziran.local.toml"


def lines(directory, *args):
    return [line for line in align.git(directory, *args).splitlines() if line]


def head(directory):
    return align.git(directory, "rev-parse", "HEAD").strip()


def inspect(directory, label, files):
    """The commit on origin that this checkout can move to, or an error."""
    align.git(directory, "fetch", "-q", "--recurse-submodules=no", "origin")
    unpushed = lines(directory, "log", "--format=%h %s", "origin/master..HEAD")
    if unpushed:
        raise align.AlignError("%s has commits that are not on origin/master: %s"
                               % (label, "; ".join(unpushed[:3])))
    edited = files and lines(directory, "status", "--porcelain", "--untracked-files=no", "--",
                             *files)
    if edited:
        raise align.AlignError("%s has uncommitted edits in %s"
                               % (label, ", ".join(line[3:] for line in edited)))
    tip = align.git(directory, "rev-parse", "origin/master").strip()
    # Git moves the checkout only when nobody's open edits are in the way.
    newer = set(lines(directory, "diff", "--name-only", "HEAD", tip))
    blocked = newer & set(lines(directory, "diff", "--name-only", "--ignore-submodules=all", "HEAD"))
    if blocked:
        raise align.AlignError("%s has uncommitted edits in files that origin/master also changed: %s"
                               % (label, ", ".join(sorted(blocked))))
    return tip


def forward(directory):
    align.git(directory, "merge", "-q", "--ff-only", "origin/master")


def publish(directory, label, message, paths):
    """Commit PATHS and push. A refused push takes the commit back."""
    align.git(directory, "commit", "-q", "-m", message, "--", *paths)
    try:
        align.git(directory, "push", "-q", "origin", "HEAD:master")
    except align.AlignError as error:
        align.git(directory, "reset", "-q", "--soft", "HEAD~1")
        align.git(directory, "reset", "-q", "--", *paths)
        raise align.AlignError("%s was not pushed; run the same command again (%s)" % (label, error))
    return head(directory)


def manifest(directory, commit):
    return align.git(directory, "show", "%s:%s" % (commit, MANIFEST))


def inspect_module(module):
    tip = inspect(module["path"], "modules/" + module["dir"], [MANIFEST])
    data = json.loads(manifest(module["path"], tip))
    return tip, dict(data.get("dependencies") or {})


def pinned(text, commits):
    """TEXT with every exact pin of a package in COMMITS set to its commit."""
    return re.sub(r'"([\w.-]+/[\w.-]+)"(\s*[:=]\s*)"([0-9a-f]{40})"',
                  lambda m: '"%s"%s"%s"' % (m[1], m[2], commits.get(m[1], m[3])), text)


def dependents(modules, start):
    """START and everything above it, in the order in which commits are made."""
    order = align.graph(modules)[2]
    found = set(start)
    for name in order:
        needs = modules[name]["dependencies"]
        if any(needs.get(d) and align.BARE.match(str(needs[d])) for d in found if d != name):
            found.add(name)
    return [name for name in order if name in found]


def compiles(root, paths, by_dir, commits):
    """Refuse pins with which the SDK's committed C and Java stop compiling."""
    tool = os.path.join(root, "tools", "check_committed.py")
    if not os.path.exists(tool):
        return
    pins = ["--pin=%s=%s" % (path, commits[by_dir[path.split("/", 1)[1]]]) for path in paths]
    if subprocess.run([sys.executable, tool, *pins], check=False).returncode:
        raise align.AlignError("the SDK does not compile with these modules; its pins stay")


def raise_modules(root, names, dry):
    tip = inspect(root, "the SDK", [sdk_modules.LOCK])
    if head(root) != tip:
        if dry:
            raise align.AlignError("the SDK checkout is behind origin/master")
        forward(root)
    modules = align.load(root)
    by_dir = {module["dir"]: name for name, module in modules.items()}
    for name in names:
        if name not in by_dir:
            raise align.AlignError("unknown module %s" % name)
    start = {by_dir[name] for name in names} | set(align.plan(modules)["wrong"])
    # Newer manifests may add pins, so look again until the set stays the same.
    tips, chain = {}, dependents(modules, start)
    # Fetch independent repositories together. Apply results in graph order
    # and finish every preflight before changing the first manifest.
    with ThreadPoolExecutor(max_workers=4) as pool:
        while pending := [name for name in chain if name not in tips]:
            results = pool.map(inspect_module, (modules[name] for name in pending))
            for name, result in zip(pending, results):
                tips[name], modules[name]["dependencies"] = result
            chain = dependents(modules, start)
    align.graph(modules)  # refuses a cycle, which no raise can settle
    align.refuse_newer_operations(root, "HEAD", modules, {name: tips[name] for name in chain})
    if dry:
        print("would raise: %s" % (", ".join(modules[n]["dir"] for n in chain) or "nothing"))
        return
    commits = {name: module["gitlink"] for name, module in modules.items()}
    for name in chain:
        module = modules[name]
        if head(module["path"]) != tips[name]:
            forward(module["path"])
        path = os.path.join(module["path"], MANIFEST)
        with open(path, encoding="utf-8") as handle:
            old = handle.read()
        new = pinned(old, {d: commits[d] for d in module["dependencies"] if d in commits})
        commits[name] = tips[name]
        if new == old:
            continue
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(new)
        changed = sorted(modules[d]["dir"] for d in module["dependencies"]
                         if d in commits and module["dependencies"][d] != commits[d]
                         and align.BARE.match(str(module["dependencies"][d])))
        try:
            commits[name] = publish(module["path"], "modules/" + module["dir"],
                                    "Pin the current " + ", ".join(changed), [MANIFEST])
        except align.AlignError:
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(old)
            raise
        print("raised %s %s" % (module["dir"], commits[name][:12]))
    paths = ["modules/" + modules[n]["dir"] for n in chain if commits[n] != modules[n]["gitlink"]]
    if paths:
        for path in paths:
            name = by_dir[path.split("/", 1)[1]]
            if head(os.path.join(root, path)) != commits[name]:
                raise align.AlignError("%s moved meanwhile; run the same command again" % path)
        compiles(root, paths, by_dir, commits)
        what = ", ".join(names) if names else "modules"
        before = {module["dir"]: module["gitlink"] for module in modules.values()}
        updated = {modules[n]["dir"]: commit for n, commit in commits.items()}
        original = align.git(root, "show", "HEAD:" + sdk_modules.LOCK)
        try:
            sdk_modules.save(root, before, updated)
        except ValueError as error:
            raise align.AlignError(str(error)) from error
        try:
            publish(root, "the SDK", "Raise %s and the modules that pin them" % what, [sdk_modules.LOCK])
        except align.AlignError:
            sdk_modules.save(root, updated, before, original=original)
            raise
    if align.check(align.load(root)):
        raise align.AlignError("pins still differ")
    print("SDK %s" % head(root))
    cohort = os.path.join(root, "tools", "packages", "cohort.py")
    if not dry and os.path.exists(cohort):
        # Only a note: the package job publishes these pins later.
        subprocess.run([sys.executable, cohort, "published"], check=False)


def read_app(directory):
    """The files of an app; one that is no package has no zx-package.json."""
    kept = {}
    for file in (*APP_FILES, LINKS):
        path = os.path.join(directory, file)
        kept[file] = open(path, "rb").read() if os.path.exists(path) else None
    return kept


def needed(kept, commits):
    """The packages an app reaches: Ziran refuses a link to any other."""
    found = set()
    todo = re.findall(r'"([\w.-]+/[\w.-]+)"\s*=', kept["ziran.toml"].decode())
    todo += json.loads(kept[MANIFEST] or "{}").get("dependencies") or {}
    while todo:
        name = todo.pop()
        if name in commits and name not in found:
            found.add(name)
            commit, path = commits[name]
            todo += json.loads(manifest(path, commit)).get("dependencies") or {}
    return sorted(found)


def named_sources(toml):
    """The packages in [sources]: Ziran takes a linked one from its commit."""
    section = re.search(r"^\[sources\]\n(.*?)(?=^\[|\Z)", toml, re.M | re.S)
    return set(re.findall(r'^"([\w.-]+/[\w.-]+)"\s*=', section[1], re.M)) if section else set()


def refuse_local(label, lock, toml):
    """A lock with "local" entries works only beside the linked checkouts."""
    local = sorted(name for name, entry in json.loads(lock)["packages"].items()
                   if entry.get("local"))
    if local:
        missing = [name for name in local if name not in named_sources(toml)]
        raise align.AlignError(
            "%s: ziran.lock has local packages, which work only on this computer: %s; "
            "missing in [sources] of ziran.toml: %s"
            % (label, ", ".join(local), ", ".join(missing) or "none"))


def refuse_latest(app, label):
    """An app names exact versions: "latest" is another package tomorrow."""
    loose = []
    for file, parse in (("ziran.toml", tomllib.loads), (MANIFEST, json.loads)):
        if file == MANIFEST and not align.git(app, "ls-tree", "HEAD", "--", file):
            continue
        dependencies = parse(align.git(app, "show", "HEAD:" + file)).get("dependencies") or {}
        loose += ["%s in %s" % (name, file) for name, pin in dependencies.items() if pin == "latest"]
    if loose:
        raise align.AlignError('%s: "latest" is no exact version: %s' % (label, ", ".join(loose)))


def check_apps(apps):
    """Check the committed descriptors and locks of APPS."""
    for app in apps:
        label = os.path.basename(os.path.abspath(app))
        refuse_latest(app, label)
        lock, toml = (align.git(app, "show", "HEAD:" + file)
                      for file in ("ziran.lock", "ziran.toml"))
        refuse_local(label, lock, toml)
        print("PASS %s names and locks every package at a commit" % label)


def raise_app(root, directory, commits, ziran):
    """Pin one app to the SDK's modules and to the apps raised before it."""
    label = os.path.basename(directory)
    tip = inspect(directory, label, APP_FILES)
    if head(directory) != tip:
        forward(directory)
    kept = read_app(directory)
    done = False
    try:
        for file in APP_FILES[:2]:
            if kept[file] is None:
                continue
            text = kept[file].decode()
            with open(os.path.join(directory, file), "w", encoding="utf-8") as handle:
                handle.write(pinned(text, {n: c for n, (c, _path) in commits.items()}))
        with open(os.path.join(directory, LINKS), "w", encoding="utf-8") as handle:
            handle.write("[links]\n" + "".join('"%s" = "%s"\n' % (name, commits[name][1])
                                              for name in needed(kept, commits)))
        # Update keeps a package local when the old lock had it so.
        old = kept["ziran.lock"]
        if old and any(e.get("local") for e in json.loads(old).get("packages", {}).values()):
            os.unlink(os.path.join(directory, "ziran.lock"))
        entry = re.search(r'^(?:source|entry) = "(.+)"', kept["ziran.toml"].decode(), re.M)[1]
        environment = dict(os.environ, ZIRAN_ROOT=root)
        for step in (["update"], ["check", entry]):
            result = subprocess.run([ziran, *step], cwd=directory, env=environment,
                                    capture_output=True, text=True)
            if result.returncode:
                raise align.AlignError("%s: ziran %s failed: %s"
                                       % (label, step[0], (result.stderr or result.stdout)[-600:]))
        with open(os.path.join(directory, "ziran.lock"), encoding="utf-8") as handle:
            lock = handle.read()
        refuse_local(label, lock, kept["ziran.toml"].decode())
        locked = json.loads(lock)["packages"]
        for name, package_lock in locked.items():
            if name in commits and package_lock.get("commit") != commits[name][0]:
                raise align.AlignError("%s: the lock has %s at %s, the SDK at %s; is its checkout "
                                       "at the SDK's commit?" % (label, name, package_lock.get("commit"),
                                                                 commits[name][0][:12]))
        changed = [line[3:] for line in lines(directory, "status", "--porcelain", "--", *APP_FILES)]
        if changed:
            publish(directory, label, "Pin the modules of ziran " + head(root)[:9], changed)
        done = True
    finally:
        for file, content in kept.items():
            path = os.path.join(directory, file)
            if file != LINKS and done:
                continue
            if content is None:
                if os.path.exists(path):
                    os.unlink(path)
            else:
                with open(path, "wb") as handle:
                    handle.write(content)
    if kept[MANIFEST]:
        commits[json.loads(kept[MANIFEST])["name"]] = (head(directory), directory)
    print("app %s %s" % (label, head(directory)))


def run(root, names, apps, dry, ziran):
    raise_modules(root, names, dry)
    if dry or not apps:
        return
    for module in align.load(root).values():
        if module["relation"] == "behind":
            align.git(module["path"], "merge", "-q", "--ff-only", module["gitlink"])
    modules = align.load(root)
    commits = {name: (module["gitlink"], module["path"]) for name, module in modules.items()}
    reached = set()
    for app in apps:
        reached.update(needed(read_app(app), commits))
    away = [modules[name]["dir"] for name in reached if modules[name]["relation"] != "same"]
    if away:
        raise align.AlignError("the apps need modules at the SDK's commit; not there: "
                               + ", ".join(sorted(away)))
    for app in apps:
        raise_app(root, os.path.abspath(app), commits, ziran)
