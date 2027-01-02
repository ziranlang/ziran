#!/usr/bin/env python3
"""Functions that the Wasm engine translates while a program runs.

usage: live_code.py [--damage ROUNDS] [SOURCE...]

Each program runs natively, then in the engine: interpreted, with functions translated
after two calls or loop turns, with these translated between the program's turns as in
a page, and with every function translated before it starts. That engine keeps the C stack
of a call that waits with Asyncify. Each program also runs in one without Asyncify that
is cut to what the program needs. All must print the same and end the same way. --damage
also changes random bytes of the images and compares the interpreted with the translated
run."""
import argparse
import collections
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import random
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/zx-image"))
from web_programs import LUA, OTHERS  # noqa: E402

# Until 1931 clocks there were 3 hours, 50 minutes and 40 seconds behind.
ENVIRONMENT = dict(os.environ, ZIRAN_ROOT=str(ROOT), TZ="America/Asuncion")
SOURCES = ["value", "native", "protect", "frontend", "number", "load", "resources", "execute",
           "apps", "async", "fiber", "context", "pattern", "compiled", "wasm/translate",
           "wasm/no_bodies"]
WAITING = ("async", "fiber", "context")
MODES = ("off", "now", "live", "all")
# Uses io, which only a host with files has.
ELSEWHERE = {"output"}
# More calls wait at once than there is memory for their C stacks, which Asyncify keeps.
DEEP = {"waiting_deep.js"}


def run(command, limit=120, **more):
    return subprocess.run([str(part) for part in command], capture_output=True, timeout=limit,
                          env=ENVIRONMENT, stdin=subprocess.DEVNULL, **more)


def engine(work, page=False, turns=2, parts=False, waits=False):
    """The script that starts the engine in Node, or with PAGE the one a page loads. It
    looks for busy functions every TURNS calls and loop turns. PARTS: the engine to cut
    for each program, or with WAITS for each that waits, as tools/web/natives.ts compiles
    it."""
    work.mkdir(exist_ok=True)
    emcc = os.environ.get("EMCC") or shutil.which("emcc")
    if not emcc:
        raise SystemExit("live_code.py needs emcc in PATH or EMCC")
    flags = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-error=deprecated",
             f"-DZX_LIVE_CODE={turns}", "-I", ROOT / "src"]
    if parts:
        flags += ["-DZX_PARTS", "-DZX_RESUMABLE" if waits else "-DZX_NO_ASYNC",
                  "-fwasm-exceptions", "-sSUPPORT_LONGJMP=wasm"]
        linking = []
    else:
        flags += ["-DZX_WASM_ASYNCIFY", "-sSUPPORT_LONGJMP=emscripten"]
        linking = ["-sASYNCIFY=1", "-sASYNCIFY_STACK_SIZE=65536",
                   "-sBINARYEN_EXTRA_PASSES=--pass-arg=asyncify-export-globals"]
    without = () if not parts else ("context",) if waits else WAITING
    names = ["wasm/table"] * parts + [name for name in SOURCES if name not in without]
    sources = [ROOT / f"src/zx/{name}.c" for name in names]
    sources += [ROOT / "src/pcre2.c", ROOT / "modules/json/host.c",
                ROOT / "modules/time/clock-host.c", ROOT / "tests/zx-image/live_host.c"]
    compiler = ROOT / "src/compiler"
    lua = json.loads((compiler / "frontends/lua/runtime-package.json").read_text())
    sources.extend(compiler / name for name in lua["sources"])
    own = {"compiled", "translate", "no_bodies", "live_host", "table"}

    def build(source):
        output = work / f"{source.parent.name}-{source.stem}.o"
        strict = [] if source.stem in own else ["-w"]
        done = run([emcc, *flags, *strict, "-c", source, "-o", output], 600)
        if done.returncode:
            raise SystemExit(done.stderr.decode()[-3000:])
        return output

    with ThreadPoolExecutor(int(os.environ.get("ZIRAN_BUILD_JOBS", "4"))) as pool:
        objects = list(pool.map(build, sources))
    output = work / ("engine.js" if page else "engine.cjs")
    place = (["-sENVIRONMENT=web,worker", "-sMODULARIZE=1", "-sEXPORT_NAME=startEngine",
              "-sFORCE_FILESYSTEM=1", "-sINCOMING_MODULE_JS_API=arguments,preRun,stdout,"
              "printErr,onExit,onAbort,instantiateWasm", "-sEXPORTED_RUNTIME_METHODS=FS"]
             if page else ["-sENVIRONMENT=node", "-sNODERAWFS=1"])
    options = [emcc, *flags, *linking, "-sALLOW_MEMORY_GROWTH=1", "-sALLOW_TABLE_GROWTH=1",
               "-sSTACK_SIZE=2097152", "-sEXIT_RUNTIME=1", *place, *objects]
    if parts:
        (work / "second").mkdir(exist_ok=True)
        linked = run(["node", ROOT / "tests/zx-image/cut_engine.ts", "--link", output,
                      work / "second", *options], 600)
    else:
        linked = run([*options, "-o", output], 600)
    if linked.returncode:
        raise SystemExit(linked.stderr.decode()[-3000:])
    if page:
        return output
    # The mode stands before the engine's own arguments, with a number for changes.
    start = work / "run.cjs"
    start.write_text("const [mode, engine] = process.argv.splice(2, 1)[0].split('@');\n"
                     "[globalThis.zxLiveCode, globalThis.zxLiveChanges] = mode.split('+');\n"
                     "const files = require('fs'), read = files.readFileSync;\n"
                     "files.readFileSync = (name, ...more) =>\n"
                     "  read(engine && /engine\\.wasm$/.test(name) ? engine : name, ...more);\n"
                     "globalThis.zxLiveStatistics = { functions: 0, modules: 0, bytes: 0 };\n"
                     "process.on('exit', () => files.writeSync(2, '\\ntranslated ' +\n"
                     "  globalThis.zxLiveStatistics.functions));\n"
                     "require('./engine.cjs');\n")
    return start


def cut(work, image):
    """The folder with the script for this image, and the engine for only it."""
    output = image.with_suffix(".wasm")
    done = run(["node", ROOT / "tests/zx-image/cut_engine.ts", work / "parts/engine.wasm",
                work / "waits/engine.wasm", output, image])
    if done.returncode:
        raise SystemExit(done.stderr.decode()[-3000:])
    return work / done.stdout.decode().strip(), output


def outcome(command, limit=60):
    """The output, whether it failed, the error and how many functions were translated."""
    try:
        done = run(command, limit)
    except subprocess.TimeoutExpired:
        return b"", "time", "", 0
    text = done.stderr.decode(errors="replace")
    count = re.search(r"translated (\d+)$", text)
    error = re.search(r"^ziran: .*", text, re.M)
    fault = re.search(r"RuntimeError|CompileError|LinkError|WebAssembly\.\w+\(\).*", text)
    note = fault[0] if fault else error[0] if error else ""
    # A waiting call needs two pieces of memory, and it may run out at either of them.
    note = re.sub(r"(cannot allocate a coroutine) (?:stack|continuation)$", r"\1", note)
    return done.stdout, bool(done.returncode), note, int(count[1]) if count else 0


def programs(work, chosen):
    if chosen:
        return {str(path): Path(path).resolve() for path in chosen}
    found = {}
    for name, text in LUA.items():
        if name in ELSEWHERE:
            continue
        found[name] = work / f"{name}.lua"
        found[name].write_text(text + "\n")
    for name, (kind, text) in OTHERS.items():
        found[name] = work / f"{name}.{kind}"
        found[name].write_text(text)
    for folder in ("tests/zx-image/live_code", "tests/compiler/source_lines"):
        for path in sorted((ROOT / folder).iterdir()):
            found[path.name] = path
    found["shared_methods"] = ROOT / "tests/zx-image/shared_methods/main.ts"
    return found


def compare(start, work, name, source):
    image = work / (re.sub(r"\W+", "-", name) + ".zx")
    built = run([ROOT / "build/ziran-compile", "build", source, "--target", "zx", "-o", image],
                cwd=ROOT)
    if built.returncode:
        return name, None, f"build exited {built.returncode}: " + built.stderr.decode()[-300:], 0
    native = outcome([ROOT / "build/ziran-run", image])
    folder, own = cut(work, image)
    results = {f"cut, {mode}": outcome(["node", folder / "run.cjs", f"{mode}@{own}", image])
               for mode in MODES}
    if Path(name).name not in DEEP:
        results.update((mode, outcome(["node", start, mode, image])) for mode in MODES)
    wrong = [f"{mode}: {got[:3]}" for mode, got in results.items() if got[:2] != native[:2]]
    errors = {got[2] for got in results.values()}
    if len(errors) > 1:
        wrong.append(f"other errors: {errors}")
    if not results["cut, all"][3]:
        wrong.append("nothing was translated")
    text = f"expected {native[:3]}\n  " + "\n  ".join(wrong) if wrong else ""
    return name, image, text, results["cut, now"][3]


def damage(start, work, job):
    image, seed = job
    dice = random.Random(f"{image.name} {seed}")
    data = bytearray(image.read_bytes())
    for _ in range(dice.choice([1, 1, 2, 4])):
        data[dice.randrange(len(data))] = dice.randrange(256)
    copy = work / f"{image.stem}-{seed}.zx"
    copy.write_bytes(data)
    plain, translated = (outcome(["node", start, mode, copy], 20) for mode in ("off", "all"))
    copy.unlink()
    if plain[:3] != translated[:3]:
        return f"{image.name} seed {seed}: {plain[:3]} | {translated[:3]}"
    return "refused" if "damaged" in plain[2] or "ZX01" in plain[2] else "same"


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--damage", type=int, default=0)
    parser.add_argument("source", nargs="*")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="live-code-") as folder:
        work = Path(folder).resolve()
        start = engine(work)
        engine(work / "parts", parts=True)
        engine(work / "waits", parts=True, waits=True)
        with ThreadPoolExecutor(4) as pool:
            done = list(pool.map(lambda item: compare(start, work, *item),
                                 programs(work, options.source).items()))
            failed = [(name, text) for name, _, text, _ in done if text]
            jobs = [(image, seed) for _, image, text, _ in done if image and not text
                    for seed in range(options.damage)]
            changed = collections.Counter(pool.map(lambda job: damage(start, work, job), jobs))
    for name, text in failed:
        print(f"FAIL {name}: {text}", file=sys.stderr)
    different = [text for text in changed if text not in ("refused", "same")]
    for text in different:
        print(f"FAIL damaged {text}", file=sys.stderr)
    if failed or different:
        raise SystemExit(f"FAIL: {len(failed)} programs, {len(different)} damaged images")
    print(f"PASS {len(done)} programs run the same interpreted and translated; "
          f"{sum(count for *_, count in done)} functions and loops were translated live")
    if jobs:
        print(f"PASS {len(jobs)} damaged images: {changed['refused']} refused, "
              f"{changed['same']} the same")


if __name__ == "__main__":
    main()
