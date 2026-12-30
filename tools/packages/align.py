#!/usr/bin/env python3
"""Audit and rewrite literal sibling package pins against the committed SDK.

A module's zx-package.json may pin a sibling package (another module of the
SDK) to an exact bare commit. zxpm accepts that pin only when it names the
commit the sibling holds in the cohort, which for a publication is the SDK
gitlink. The graph is read from committed bytes: the SDK's committed
gitlinks and each module's zx-package.json at its gitlink. Local checkouts
are compared separately and never trusted for the graph.

  plan            read-only. Prints every mismatched edge, the full
                  downstream closure of every module that has to change, the
                  modules that can change now (settled, with settled
                  dependencies), everything blocked with its reason, and the
                  local state of unsettled checkouts (remote head, whether
                  the gitlink..HEAD difference touches only zx-package.json).
  check           read-only. Lists every pin that differs from the SDK's gitlink
                  and exits 1 when there is one. --commit checks another commit
                  than HEAD, as a pre-push hook needs it.
  raise MODULE    takes the newest pushed commit of the named modules into the SDK,
                  pins them again in every module above them, in the right order,
                  and commits and pushes each module and then the SDK. Without a
                  name it repairs the pins that differ. --app DIRECTORY also pins
                  an app outside the SDK, --dry-run only lists the modules.
  rewrite MODULE  edits only the zx-package.json of each named module whose
                  rewrite is ready now: its checkout must equal its gitlink,
                  hold no staged or tracked changes, and its manifest bytes
                  must equal the committed ones, rechecked immediately
                  before writing. Nothing is staged, committed or pushed;
                  review and commit outside the tool, pin in the SDK, then
                  plan again for the next layer.

Pins equal to `latest` or build-qualified (<commit>+<build>) are left as they
are. A sibling counts as unsettled when its checkout is not at its gitlink;
every module depending on it, directly or transitively, is blocked.
"""

import argparse
import json
import os
import re
import subprocess
import sys

BARE = re.compile(r"^[0-9a-f]{40}$")


class AlignError(Exception):
    pass


def git(directory, *args):
    result = subprocess.run(["git", "-C", directory, *args], capture_output=True, text=True)
    if result.returncode:
        raise AlignError("git %s in %s: %s" % (" ".join(args), directory, result.stderr.strip()))
    return result.stdout


def succeeds(directory, *args):
    return subprocess.run(["git", "-C", directory, *args], capture_output=True).returncode == 0


def committed_gitlinks(root, commit="HEAD"):
    links = {}
    for line in git(root, "ls-tree", commit, "modules/").splitlines():
        mode, kind, sha, path = line.split(None, 3)
        if mode == "160000" and kind == "commit":
            links[path.split("/", 1)[1]] = sha
    return links


def local_state(path, link):
    head = git(path, "rev-parse", "HEAD").strip()
    if head == link:
        relation = "same"
    elif succeeds(path, "merge-base", "--is-ancestor", link, head):
        relation = "ahead"
    elif succeeds(path, "merge-base", "--is-ancestor", head, link):
        relation = "behind"
    else:
        relation = "diverged"
    tracked = [line for line in git(path, "status", "--porcelain", "--untracked-files=no")
               .splitlines() if line]
    staged = bool(git(path, "diff", "--cached", "--name-only").strip())
    return head, relation, tracked, staged


def load(root, commit="HEAD"):
    modules = {}
    for entry, link in sorted(committed_gitlinks(root, commit).items()):
        path = os.path.join(root, "modules", entry)
        if not os.path.exists(os.path.join(path, ".git")):
            continue
        shown = subprocess.run(["git", "-C", path, "show", "%s:zx-package.json" % link],
                               capture_output=True, text=True)
        if shown.returncode:
            if not succeeds(path, "cat-file", "-e", link + "^{commit}"):
                raise AlignError("modules/%s: gitlink %s is not available locally" % (entry, link[:12]))
            continue
        try:
            data = json.loads(shown.stdout)
        except ValueError as error:
            raise AlignError("modules/%s: committed zx-package.json is invalid: %s" % (entry, error))
        name = data.get("name")
        if not isinstance(name, str) or name in modules:
            raise AlignError("modules/%s: missing or duplicate package name %r" % (entry, name))
        head, relation, tracked, staged = local_state(path, link)
        modules[name] = {"dir": entry, "path": path, "gitlink": link, "head": head,
                         "relation": relation, "tracked": tracked, "staged": staged,
                         "committed": shown.stdout,
                         "dependencies": dict(data.get("dependencies") or {})}
    return modules


def refuse_newer_operations(root, sdk, modules, commits):
    """Every zxv_ operation a module calls must be in the compiler that SDK commit SDK pins."""
    compiler = git(root, "rev-parse", sdk + ":src/compiler").strip()
    source = os.path.join(root, "src/compiler")
    entry = git(source, "ls-tree", compiler, "--", "frontends/c99")
    if entry.startswith("160000 commit "):
        header = git(os.path.join(source, "frontends/c99"), "show",
                     entry.split()[2] + ":include/ziran_value.h")
    else:
        header = git(source, "show", compiler + ":frontends/c99/include/ziran_value.h")
    known = set(re.findall(r"\bzxv_\w+", header))
    missing = []
    for name, commit in commits.items():
        grep = subprocess.run(["git", "-C", modules[name]["path"], "grep", "-hw", "zxv_[A-Za-z0-9_]*",
                               commit, "--", "*.c", "*.h"], capture_output=True, text=True)
        if grep.returncode > 1:
            raise AlignError("modules/%s: %s" % (modules[name]["dir"], grep.stderr.strip()))
        own = set(re.findall(r"#\s*define\s+(zxv_\w+)", grep.stdout))
        for operation in sorted(set(re.findall(r"\b(zxv_\w+)\s*\(", grep.stdout)) - known - own):
            missing.append("%s in modules/%s" % (operation, modules[name]["dir"]))
    if missing:
        raise AlignError("the SDK's compiler %s does not know %s; pin the newer compiler first"
                         % (compiler[:12], ", ".join(missing)))


def cycle(needs, done):
    """A shortest cycle in NEEDS, starting at its first name."""
    found = None
    for start in sorted(needs):
        ways, seen = [[start]], set()
        while ways:
            way = ways.pop(0)
            for name in sorted(needs[way[-1]] - done):
                if name == start and (not found or len(way) < len(found) - 1):
                    found = [*way, name]
                if name not in seen:
                    seen.add(name)
                    ways.append([*way, name])
    return found


def graph(modules):
    """Bare sibling edges; self pins, cycles and missing ziran siblings are errors."""
    edges, kinds = [], {"bare": 0, "latest": 0, "qualified": 0, "other": 0}
    for name, module in modules.items():
        for dependency, value in module["dependencies"].items():
            if dependency not in modules:
                if dependency.split("/", 1)[0] == name.split("/", 1)[0]:
                    raise AlignError("%s depends on %s, which is not an SDK module"
                                     % (name, dependency))
                continue
            if dependency == name:
                raise AlignError("%s pins itself" % name)
            if value == "latest":
                kinds["latest"] += 1
            elif isinstance(value, str) and BARE.match(value):
                kinds["bare"] += 1
                edges.append((name, dependency, value))
            elif isinstance(value, str) and "+" in value:
                kinds["qualified"] += 1
            else:
                kinds["other"] += 1
    needs = {name: set() for name in modules}
    for module, dependency, _pin in edges:
        needs[module].add(dependency)
    done, ordered = set(), []
    while needs:
        ready = sorted(name for name, wanted in needs.items() if wanted <= done)
        if not ready:
            raise AlignError("sibling pin cycle: %s" % " -> ".join(cycle(needs, done)))
        for name in ready:
            ordered.append(name)
            done.add(name)
            del needs[name]
    return edges, kinds, ordered


def plan(modules):
    edges, kinds, ordered = graph(modules)
    dependents, wrong = {}, {}
    needs = {name: set() for name in modules}
    for module, dependency, pin in edges:
        dependents.setdefault(dependency, set()).add(module)
        needs[module].add(dependency)
        if pin != modules[dependency]["gitlink"]:
            wrong.setdefault(module, []).append((dependency, pin, modules[dependency]["gitlink"]))
    # Every module that has to change: the wrong ones and everything above them.
    closure, frontier = set(wrong), list(wrong)
    while frontier:
        for parent in dependents.get(frontier.pop(), ()):
            if parent not in closure:
                closure.add(parent)
                frontier.append(parent)
    unsettled = {n for n, m in modules.items() if m["relation"] != "same"}
    blocked, depth, groups = {}, {}, []
    for name in ordered:
        module = modules[name]
        reasons = []
        if name in unsettled:
            reasons.append("checkout is %s of its gitlink" % module["relation"])
        elif name in closure and (module["staged"] or module["tracked"]):
            reasons.append("checkout has uncommitted tracked or staged changes")
        for dependency in sorted(needs[name]):
            if dependency in blocked:
                reasons.append("depends on unsettled %s" % modules[dependency]["dir"])
        if reasons:
            blocked[name] = reasons
        elif name in closure:
            # Only exact pins create ordering constraints. A shared consumer
            # appears once, after its last affected dependency has landed.
            level = 1 + max((depth[d] for d in needs[name] if d in depth), default=-1)
            depth[name] = level
            if level == len(groups):
                groups.append([])
            groups[level].append(name)
    ready = {name: wrong[name] for name in groups[0]} if groups else {}
    return {"edges": edges, "kinds": kinds, "order": ordered, "wrong": wrong,
            "closure": closure, "blocked": {n: v for n, v in blocked.items() if n in closure},
            "ready": ready, "groups": groups, "needs": needs, "unsettled": unsettled}


def check(modules):
    result = plan(modules)
    for name in result["order"]:
        for dependency, pin, link in result["wrong"].get(name, []):
            print("align: %s pins %s %s, the SDK has %s"
                  % (name, dependency, pin[:12], link[:12]), file=sys.stderr)
    count = sum(len(edges) for edges in result["wrong"].values())
    if not count:
        print("PASS %d pins between modules match the SDK" % result["kinds"]["bare"])
        return 0
    print("align: %d pins differ in %s. Repair them with: python3 tools/packages/align.py raise"
          % (count, ", ".join(modules[n]["dir"] for n in result["order"]
                              if n in result["closure"])), file=sys.stderr)
    return 1


def ahead_detail(module):
    remote = git(module["path"], "ls-remote", "origin", "refs/heads/master").split()
    remote_head = remote[0] if remote else ""
    files = git(module["path"], "diff", "--name-only", module["gitlink"], module["head"]).split()
    return remote_head == module["head"], files == ["zx-package.json"], len(files)


def report(modules, result):
    kinds = result["kinds"]
    edges_wrong = sum(len(v) for v in result["wrong"].values())
    print("sibling pins: %d bare, %d latest, %d build-qualified, %d other"
          % (kinds["bare"], kinds["latest"], kinds["qualified"], kinds["other"]))
    print("bare edges disagreeing with the committed SDK gitlink: %d of %d, in %d modules"
          % (edges_wrong, kinds["bare"], len(result["wrong"])))
    print("full closure (modules that must get a new commit): %d" % len(result["closure"]))
    print("ready now (settled, clean, settled dependencies): %d modules, %d edges"
          % (len(result["ready"]), sum(len(v) for v in result["ready"].values())))
    for name in result["order"]:
        for dependency, old, new in result["ready"].get(name, []):
            print("  ready %s: %s %s -> %s" % (modules[name]["dir"], modules[dependency]["dir"],
                                               old[:12], new[:12]))
    for index, group in enumerate(result["groups"], 1):
        print("  group %d%s: %s" % (index, " (ready)" if index == 1 else " (replan after prior pins)",
                                    ", ".join(modules[n]["dir"] for n in group)))
    for name in result["order"]:
        if name in result["blocked"]:
            print("  blocked %s: %s" % (modules[name]["dir"], "; ".join(result["blocked"][name])))
    for relation in ("ahead", "behind", "diverged"):
        names = sorted(n for n in result["unsettled"] if modules[n]["relation"] == relation)
        for name in names:
            module = modules[name]
            line = "  %s %s: HEAD %s, gitlink %s" % (relation, module["dir"], module["head"][:12],
                                                    module["gitlink"][:12])
            if relation == "ahead":
                on_origin, manifest_only, count = ahead_detail(module)
                line += ", HEAD %s origin, %s" % (
                    "is" if on_origin else "is NOT",
                    "manifest-only difference" if manifest_only else "%d files differ" % count)
            elif relation == "behind":
                identical = module["tracked"] and all(
                    line_[3:] == "zx-package.json" for line_ in module["tracked"]) and open(
                        os.path.join(module["path"], "zx-package.json"),
                        encoding="utf-8").read() == module["committed"]
                line += ", working manifest %s the gitlink's" % (
                    "equals" if identical else "differs from")
            print(line)


def verify_rewrite(root, modules, result, name):
    # Ignore unrelated SDK commits. A moved direct or transitive exact pin
    # invalidates the plan even when the consumer itself is still clean.
    links = committed_gitlinks(root)
    seen, pending = set(), [name]
    while pending:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        module = modules[current]
        if (links.get(module["dir"]) != module["gitlink"] or
                git(module["path"], "rev-parse", "HEAD").strip() != module["gitlink"]):
            raise AlignError("%s changed since plan; replan %s" % (current, name))
        pending.extend(result["needs"][current])


def rewrite(root, names):
    modules = load(root)
    result = plan(modules)
    by_dir = {m["dir"]: n for n, m in modules.items()}
    if len(set(names)) != len(names):
        raise AlignError("duplicate module in rewrite")
    for directory in names:
        name = by_dir.get(directory)
        if name is None:
            raise AlignError("unknown module %s" % directory)
        if name not in result["ready"]:
            raise AlignError("%s is not ready to rewrite now" % directory)
    for directory in names:
        name = by_dir[directory]
        module = modules[name]
        path = module["path"]
        # Recheck immediately before writing: same HEAD, nothing tracked or staged.
        head, relation, tracked, staged = local_state(path, module["gitlink"])
        manifest = os.path.join(path, "zx-package.json")
        with open(manifest, encoding="utf-8") as handle:
            text = handle.read()
        if relation != "same" or tracked or staged or text != module["committed"]:
            raise AlignError("%s changed since plan; nothing written there" % directory)
        for dependency, old, new in result["ready"][name]:
            pattern = re.compile(r'("%s"\s*:\s*")%s(")' % (re.escape(dependency), old))
            if len(pattern.findall(text)) != 1:
                raise AlignError("%s: expected exactly one %s pin" % (directory, dependency))
            text = pattern.sub(lambda match: match.group(1) + new + match.group(2), text)
        data = json.loads(text)
        for dependency, _old, new in result["ready"][name]:
            if data["dependencies"][dependency] != new:
                raise AlignError("%s: %s did not take %s" % (directory, dependency, new[:12]))
        verify_rewrite(root, modules, result, name)
        # Read again without truncating. Preserve edits made during validation.
        with open(manifest, "r+", encoding="utf-8", newline="") as handle:
            if handle.read() != module["committed"]:
                raise AlignError("%s changed since plan; nothing written there" % directory)
            handle.seek(0)
            handle.write(text)
            handle.truncate()
        print("rewrote %s: %s" % (directory, ", ".join(
            "%s %s" % (modules[d]["dir"], n[:12]) for d, _o, n in result["ready"][name])))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("stage", choices=("plan", "check", "rewrite", "raise"))
    parser.add_argument("modules", nargs="*", help="rewrite and raise: module directories")
    parser.add_argument("--commit", default="HEAD", help="check: the SDK commit to check")
    parser.add_argument("--app", action="append", default=[], help="raise: an app to pin as well; check: an app whose versions and lock to check")
    parser.add_argument("--dry-run", action="store_true", help="raise: only list the modules")
    parser.add_argument("--ziran", help="raise: the compiler for the apps")
    parser.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.dirname(
        os.path.abspath(__file__)))), help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    sys.modules["align"] = sys.modules[__name__]
    import raise_pins
    try:
        if args.stage == "plan":
            modules = load(args.root)
            report(modules, plan(modules))
        elif args.stage == "check":
            if args.app:
                raise_pins.check_apps(args.app)
            modules = load(args.root, args.commit)
            refuse_newer_operations(args.root, args.commit, modules,
                                    {name: module["gitlink"] for name, module in modules.items()})
            return check(modules)
        elif args.stage == "raise":
            raise_pins.run(args.root, args.modules, args.app, args.dry_run,
                           args.ziran or os.path.join(args.root, "build", "ziran-compile"))
        else:
            if not args.modules:
                raise AlignError("rewrite needs module directories")
            rewrite(args.root, args.modules)
    except AlignError as error:
        print("align: %s" % error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
