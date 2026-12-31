#!/usr/bin/env python3
"""Run ordinary console programs in a browser and compare them with native output.

Each program is built twice: as a ZX image for ziran-run and with
`--target web` for headless Chromium. Both must print the same. They run in the
Wasm C engine; only pages that use their document run in the browser runner.
Editor previews, which reuse a cached page engine, must pick the right one after
another program used the cache. A build that needs the C engine but finds no
Emscripten must stop with a message. Name programs to run only those.

Three source checks keep the choice right: the compiler's preview cache and the
page builder must agree on the operations the browser runner lacks, that runner
must have every other one, and nothing new may create byte strings, which it
relies on never seeing.
"""

from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from web_budget import web_workers

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
DRIVER = Path(__file__).with_name("web_browser.mjs")
ENVIRONMENT = dict(os.environ, ZIRAN_ROOT=str(ROOT))

LUA = {
    "numbers": 'local s = 0 for i = 1, 10 do s = s + i / 4 end print("sum " .. s, 7 % 3, -7 % 3, 2 ^ 10, 1e100, 0.1)',
    "joining": 'print("a" .. 1 .. 2.5 .. "b", #"abc", "x" < "y", "10" + 5, tostring(nil) .. tostring(true))',
    "bytes": 'local s = "h\\195\\169llo" print(#s, s:byte(2), s:sub(1, 3), s:upper(), s:rep(2, nil), s:reverse():reverse() == s)',
    "formats": 'print(("%5d|%-5s|%05.2f|%x|%q|%%"):format(42, "ab", 3.14159, 255, "q\\"t"))',
    "patterns": 'print(("key = value"):match("(%w+)%s*=%s*(%w+)"), ("a,b,,c"):gsub(",", ";"), ("hello"):find("l+"), ("x1y22"):gsub("%d+", function(d) return "<" .. d .. ">" end))',
    "gmatching": 'local t = {} for w in ("one two  three"):gmatch("%a+") do t[#t + 1] = w end print(table.concat(t, "|"), #t)',
    "tables": 'local t = {3, 1, 2} table.insert(t, 5) table.insert(t, 1, 9) table.sort(t) print(table.concat(t, ","), table.remove(t), #t, t[1])',
    "records": 'local t = {a = 1, ["b c"] = 2, [10] = 3} t.a = nil local n = 0 for k, v in pairs(t) do n = n + v end print(n, t.a, t["b c"], next({}))',
    "sorting": 'local t = {} for i = 1, 60 do t[i] = (i * 37) % 61 end table.sort(t, function(a, b) return a > b end) print(t[1], t[30], t[60])',
    "metatables": 'local V = {} V.__index = V V.__add = function(a, b) return setmetatable({x = a.x + b.x}, V) end V.__tostring = function(v) return "V" .. v.x end V.__eq = function(a, b) return a.x == b.x end V.__call = function(v, y) return v.x * y end local a = setmetatable({x = 1}, V) local b = a + a print(tostring(b), b == setmetatable({x = 2}, V), b(21))',
    "inheritance": 'local A = {} A.__index = A function A.new(n) return setmetatable({n = n}, A) end function A:name() return "A" .. self.n end local B = setmetatable({}, {__index = A}) B.__index = B function B:name() return "B" .. A.name(self) end print(setmetatable({n = 7}, B):name(), rawget(B, "new"), getmetatable(B).__index == A)',
    "newindex": 'local log = {} local t = setmetatable({}, {__newindex = function(t, k, v) log[#log + 1] = k rawset(t, k, v * 2) end}) t.x = 4 t.x = 5 t.y = 1 print(t.x, t.y, table.concat(log, ","))',
    "closures": 'local function counter() local n = 0 return function() n = n + 1 return n end end local a, b = counter(), counter() a() a() print(a(), b())',
    "varargs": 'local function f(...) local a, b = ... return select("#", ...), b, ... end print(f(1, nil, 3)) print((f(1, 2))) print(unpack({1, 2, 3}, 2))',
    "errors": 'print(pcall(error, "plain", 0)) print(pcall(function() local x = nil return x.y end)) print(pcall(error, {code = 5}) == false, select(2, pcall(error, {code = 5})).code) print(xpcall(function() error("boom", 0) end, function(m) return "handled " .. m end))',
    "recursion": 'local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end local function loop(n) if n == 0 then return "end" end return loop(n - 1) end print(fib(20), loop(50000))',
    "control": 'local out = {} for i = 10, 1, -3 do out[#out + 1] = i end local i = 0 repeat i = i + 1 if i == 3 then break end until i > 5 while i < 8 do i = i + 2 end for k in ipairs({1, 2, nil, 4}) do out[#out + 1] = "k" .. k end print(table.concat(out, " "), i)',
    "maths": 'print(math.floor(-2.5), math.max(1, 7, 3), math.huge, -math.huge, math.fmod(-7, 3), math.sqrt(2), string.format("%.10g", math.sin(1)), tonumber("0x1F"), tonumber("z", 36), tonumber("no"))',
    "globals": 'x = 1 local function g() return _G.x + x end _G["y"] = 5 print(g(), y, type(_G), undefinedname, _VERSION)',
    "coroutines": 'local c = coroutine.create(function(a) local b = coroutine.yield(a + 1) local d = coroutine.yield(b * 2) return "end" .. d end) print(coroutine.resume(c, 1)) print(coroutine.resume(c, 10)) print(coroutine.status(c), coroutine.resume(c, 3)) print(coroutine.status(c), coroutine.resume(c))',
    "output": 'io.write("h\\195\\169 ", 1, " ", 2.5, "\\n") print(type(os.time()), os.getenv("NO_SUCH_VARIABLE"), type(os.date()))',
    "generators": 'local function range(n) return coroutine.wrap(function() for i = 1, n do coroutine.yield(i, i * i) end end) end local s = 0 for i, q in range(40) do s = s + q end local ok, e = pcall(coroutine.wrap(function() error("inside", 0) end)) print(s, ok, e)',
}

OTHERS = {
    "python": ("py", 'import json\nd = {"b": [1, 2.5, None], "a": "é"}\nprint(json.dumps(d), sorted([3, 1, 2]), len("héllo"))\nclass A:\n    def __init__(self, n): self.n = n\n    def twice(self): return self.n * 2\nprint(A(4).twice(), f"{2.5:.2f}", [x * x for x in range(5) if x % 2])\ntry:\n    raise ValueError("bad")\nexcept ValueError as e:\n    print("caught", e)\n'),
    "generatorpy": ("py", 'def g(n):\n    for i in range(n):\n        yield i * 2\nprint(list(g(4)), sum(g(10)), 2 ** 100, 7 // 2, -7 % 3)\n'),
    "typescript": ("ts", 'class A { #n = 1; get twice() { return this.#n * 2; } }\nfunction* g() { yield 1; yield 2; }\nconst m = new Map([["a", 1]]);\nconsole.log(JSON.stringify([...m]), new A().twice, [...g()].join("+"), "a-b".replace(/-/g, "."), `${0.1 + 0.2}`);\n'),
    "iterators": ("js", 'function* count(n) { for (let i = 0; i < n; i++) yield i; }\nclass Bag { *[Symbol.iterator]() { yield "a"; yield "b"; } }\nconsole.log(count(10).filter((x) => x % 2).map((x) => x * x).take(3).toArray().join());\nconsole.log(Iterator.from(new Bag()).toArray().join(), count(1) instanceof Iterator);\nconsole.log([...count(3).flatMap((x) => [x, x])].join(), count(5).reduce((a, b) => a + b));\nconsole.log([...new Map([["k", 1]]).entries().map(([k, v]) => k + v)].join());\n{ using it = count(2); console.log(it.next().value); }\n'),
    "collections": ("js", 'const a = new Set([1, 2, 3, "x"]), b = new Set([3, "x", 4]);\nconst show = (s) => [...s].join();\nconsole.log(show(a.union(b)), "|", show(a.intersection(b)), "|", show(a.difference(b)), "|", show(a.symmetricDifference(b)));\nconsole.log(a.isSubsetOf(b), new Set([3]).isSubsetOf(b), a.isSupersetOf(new Set([1])), a.isDisjointFrom(new Set([9])), a.isDisjointFrom(b));\nconst like = { size: 2, has: (k) => k === 1 || k === 7, keys: function* () { yield 7; yield 1; } };\nconsole.log(show(a.union(like)), "|", show(a.intersection(like)), "|", show(a.difference(like)), "|", show(a.symmetricDifference(like)));\nconsole.log(show(new Set([1]).union(new Map([[5, 6]]))));\nconst m = new Map([["a", 1]]);\nconsole.log(m.getOrInsert("a", 9), m.getOrInsert("b", 2), m.getOrInsertComputed("c", (k) => k + "!"), [...m].join(";"));\nconst w = new WeakMap(), key = {};\nconsole.log(w.getOrInsert(key, 5), w.getOrInsertComputed(key, () => 6));\nfor (const bad of [() => w.getOrInsert(1, 2), () => w.getOrInsertComputed("s", () => { console.log("no"); }), () => a.union([1]), () => a.union({ size: NaN }), () => a.union({ size: -1, has() {}, keys() {} }), () => Set.prototype.union.call(new Map(), a), () => m.getOrInsertComputed("z", 1), () => Map.groupBy(null, () => 1)]) {\n  try { bad(); console.log("no error"); } catch (e) { console.log(e.name); }\n}\nconst g = Map.groupBy([1, 2, 3, -0], (x, i) => (x % 2 ? "odd" : "even"));\nconsole.log([...g].map(([k, v]) => k + ":" + v.join("+")).join(" "));\nconsole.log(Set.prototype.union.name, Set.prototype.union.length, Map.groupBy.length, Object.keys(Set.prototype).length);\n'),
    "asynchronous": ("ts", 'async function f(n: number) { await null; return n + 1; }\nPromise.all([f(1), f(2)]).then((v) => console.log("later", v.join(",")));\nconsole.log("first");\n'),
    "asyncpython": ("py", (ROOT / "tests/compiler/program_end/awaited.py").read_text()),
    "taskpython": ("py", (ROOT / "tests/compiler/program_end/tasks.py").read_text()),
    "waitpython": ("py", (ROOT / "tests/compiler/program_end/waiting.py").read_text()),
    "jsonbuffer": ("ts", 'import { Buffer } from "ziran/bytes/buffer";\nconst text = "é😀";\nconsole.log(JSON.stringify({ text, list: [1, null, "\\u2028"] }), JSON.parse(JSON.stringify(text)) === text);\nconst utf8 = Buffer.from(text, "utf8");\nconsole.log(utf8.length, utf8.toString("hex"), utf8.toString("utf8") === text, utf8.toString("latin1").length, Buffer.from("é", "latin1").toString("hex"));\n'),
    "cprogram": ("c", '#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\nint main(void) {\n  char *p = malloc(16);\n  strcpy(p, "bytes");\n  printf("%s %zu %.3f %x\\n", p, strlen(p), 1.5, 255u);\n  free(p);\n  return 0;\n}\n'),
    # size_t has 32 bits in the engine.
    "deletions": ("c", '#include <stdio.h>\n#include <zx.h>\nint main(void) {\n  int wrong = 0;\n  for (int size = 16; size < 60; size++) {\n    zx_value record = zx_object();\n    for (int i = 0; i < size; i++) zx_set(record, zx_method(zx("key"), "concat", zx(i)), i);\n    for (int i = 0; i < size; i++) {\n      zx_value key = zx_method(zx("key"), "concat", zx(i));\n      zxv_delete_property(record, key);\n      wrong += zx_number(zxv_property_has(record, key)) != 0;\n      wrong += zx_length(zxv_property_keys(record)) != size - i - 1;\n    }\n  }\n  printf("wrong %d %d\\n", wrong, zx_number(zxv_gc_count()) > 0);\n  return 0;\n}\n'),
}


# What a program has to print. The others only have to print the same everywhere.
OUTPUT = {"asynchronous": "first\nlater 2,3\n", "asyncpython": "start 3\ncaught bad\nafter\n",
          "deletions": "wrong 0 1\n",
          "taskpython": (ROOT / "tests/compiler/program_end/tasks.txt").read_text()}


def tool(name):
    path = BUILD / name
    if not path.is_file():
        raise SystemExit(f"Build {path} first")
    return path


def run(command, env=ENVIRONMENT):
    return subprocess.run([str(part) for part in command], stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, text=True, timeout=180, env=env)


def browser_operations(work):
    """The preview cache and the page builder agree on the browser runner."""
    header = (ROOT / "spec/zx-spec/src/builtin_ids.h").read_text()
    names = sorted(set(re.findall(r"ZX_BUILTIN_\w+", header)) - {"ZX_BUILTIN_COUNT", "ZX_BUILTIN_IDS_H"})
    source = work / "ids.c"
    source.write_text('#include "builtin_ids.h"\n#include <stdio.h>\nint main(void) {\n'
                      + "".join(f'  if (zx_wire_builtin_valid({n})) printf("{n} %d\\n", {n});\n'
                                for n in names) + "  return 0;\n}\n")
    built = run([ROOT / "tests/standalone-cc", "-w", "-I", ROOT / "spec/zx-spec/src", source,
                 "-o", work / "ids"])
    if built.returncode:
        return built.stderr[-600:]
    ids = dict(row.split() for row in run([work / "ids"]).stdout.splitlines())
    script = (f'import {{ browserBuiltin }} from {json.dumps(str(ROOT / "src/platform/web/operations.ts"))};'
              f"console.log(JSON.stringify({json.dumps([int(i) for i in ids.values()])}"
              ".filter((id) => !browserBuiltin(id))));")
    listed = run(["node", "--input-type=module", "-e", script])
    if listed.returncode:
        return listed.stderr[-600:]
    lacking = {name for name, number in ids.items() if int(number) in json.loads(listed.stdout)}
    driver = (ROOT / "src/compiler/driver/build.c").read_text()
    body = driver.split("static int browser_builtin(", 1)[1].split("return 0;", 1)[0]
    compiled = set(re.findall(r"case (ZX_BUILTIN_\w+):", body))
    if lacking != compiled:
        return "operations.ts and build.c disagree on: " + ", ".join(sorted(lacking ^ compiled))
    # An operation the browser runner lacks but does not list would stop a page
    # that the build has sent to that runner.
    program = work / "listed.ts"
    program.write_text("console.log(1);\n")
    image = work / "listed.zx"
    built = run([tool("ziran-compile"), "build", program, "-o", image])
    if built.returncode:
        return built.stderr[-600:]
    ran = run(["node", Path(__file__).with_name("web_builtins.ts"), image,
               json.dumps([int(i) for i in ids.values()])])
    if ran.returncode or not ran.stdout:
        return f"web_builtins.ts exited {ran.returncode}: {ran.stderr[-600:]}"
    named = {int(number): name for name, number in ids.items()}
    missing = [named.get(item, item) for item in json.loads(ran.stdout)]
    return "" if not missing else (
        "operations.ts lists operations the browser runner lacks: " + ", ".join(missing))


# Only Lua and the hosts built on it use these, and they always run in the Wasm C
# executor. A page using any other operation the browser runner lacks would move
# there too, and that executor has no DOM.
ENGINE_ONLY = {"BYTES_OF", "VALUE_ID", "USERDATA_STATE", "IS_ACCESSOR", "FRAME_AT",
               "FUNCTION_INFO", "FUNCTION_LINES", "CAPTURE", "SET_CAPTURE", "FRAME_LOCAL",
               "SET_FRAME_LOCAL", "GC_COUNT", "GC_AUTOMATIC", "FIBER_NEW",
               "FIBER_RESUME", "FIBER_YIELD", "FIBER_STATE", "FIBER_CURRENT"}


def missing_operations():
    """Each new builtin and opcode has a browser version."""
    driver = (ROOT / "src/compiler/driver/build.c").read_text()
    body = driver.split("static int browser_builtin(", 1)[1].split("return 0;", 1)[0]
    lacking = set(re.findall(r"case ZX_BUILTIN_(\w+):", body))
    if lacking != ENGINE_ONLY:
        return "without a browser version: " + ", ".join(sorted(lacking ^ ENGINE_ONLY))
    schema = (ROOT / "src/zx/opcodes.ts").read_text().split("];", 1)[0]
    runner = "".join(path.read_text() for path in (ROOT / "src/platform/web").glob("*.ts"))
    lacking = [name for name in re.findall(r'\["(\w+)", \d+', schema)
               if not re.search(rf"\bOP\.{name}\b", runner)]
    return "opcodes the browser runner never names: " + ", ".join(lacking) if lacking else ""


def byte_string_sources():
    """Every place that creates a byte string is known. A new operation belongs
    outside browserBuiltin; a new provider must not serve the browser runner."""
    created = re.compile(r"\bzx_byte_string\((?!ZxRuntime)|builtin = ZX_HEAP_BYTES")
    found = {}
    for folder in ("zx-runtime/src/zx", "modules", "src/platform"):
        for path in sorted((ROOT / folder).rglob("*.[ch]")):
            if "tests" in path.relative_to(ROOT / folder).parts:
                continue
            count = len(created.findall(path.read_text(errors="replace")))
            if count:
                name = path.relative_to(ROOT).as_posix()
                name = "modules/love" if name.startswith("modules/love/") else name
                found[name] = found.get(name, 0) + count
    # LOVE always runs in the C executor, whatever it returns.
    found.pop("modules/love", None)
    # value.c: the constructor, joined and cut byte strings (which need one to
    # start from) and BYTES_OF. typed.h: ZX_MEMORY_BYTES. clib.c: the host
    # functions behind Lua's io, os and package. native.h: text for LOVE. dense.h:
    # texts of Lua, which has the C executor. time: names of zones and errors, and
    # zone files. opus: encoded packets. window.c: the pixels of a frame, for windows,
    # which run in the engine. window-web.h: the same pixels for windows in the C
    # executor. namespace, process and sqlite: contents of files, pipes, sockets and
    # databases. audio/client.c: chunks of encoded sound. The bridge gives a page those
    # as ordinary texts.
    known = {"zx-runtime/src/zx/value.c": 5, "zx-runtime/src/zx/typed.h": 1,
             "modules/host/clib.c": 1, "modules/lua/native.h": 1, "modules/lua/dense.h": 1,
             "modules/time/clock-host.c": 1, "modules/time/zone-file.h": 1,
             "modules/audio/client.c": 1, "modules/audio/opus-provider.h": 1,
             "modules/host/window.c": 2, "modules/host/window-web.h": 1,
             "modules/namespace/filesystem-host.h": 1, "modules/process/file-host.h": 1,
             "modules/process/inet-host.h": 2, "modules/process/pair-host.h": 1,
             "modules/process/spawn-pipe.h": 1, "modules/process/unix-stream-host.h": 2,
             "modules/sqlite/statement_provider.h": 1}
    return "" if found == known else f"byte strings are created in {found}, expected {known}"


def check(name, source, work, env, *, preview=False):
    page = work / name
    page.mkdir()
    image = work / f"{name}.zx"
    built = run([tool("ziran-compile"), "build", source, "-o", image])
    if built.returncode:
        return f"native build failed:\n{built.stderr[-600:]}"
    native = run([tool("ziran-run"), image])
    if native.returncode or not native.stdout:
        return f"native run failed: {native.stdout[-300:]}{native.stderr[-300:]}"
    if native.stdout != OUTPUT.get(name, native.stdout):
        return f"printed {native.stdout!r}"
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o", page / "index"],
                env=env)
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    # A preview keeps its engine in the cache instead of the output folder.
    if not preview and not (page / "index.wasm").is_file():
        return "selected the browser runner"
    shutil.copy(page / "index.html", page / "client.html")
    (work / f"{name}.txt").write_text(native.stdout)
    browser = run(["node", DRIVER, work, name])
    return browser.stderr[-1200:] if browser.returncode else ""


def react_dom(work):
    """React DOM uses the page's own document, which only the browser runner has.
    One operation missing there moves every React page to the Wasm C executor."""
    page = work / "reactdom"
    page.mkdir()
    source = work / "reactdom.tsx"
    source.write_text(f'''import {{ useEffect, useState }} from "{ROOT}/modules/react/index.c";
import {{ createRoot }} from "{ROOT}/modules/react/client.c";
import {{ createPortal, flushSync }} from "{ROOT}/modules/react/dom.c";
const host = document.createElement("div");
const side = document.createElement("div");
function App() {{
  const [count, setCount] = useState(0);
  useEffect(() => {{ side.title = "effect " + count; }}, [count]);
  return (
    <main>
      <button onClick={{() => setCount((n: number) => n + 1)}}>{{count}}</button>
      {{createPortal(<i>side {{count}}</i>, side)}}
    </main>
  );
}}
const root = createRoot(host);
flushSync(() => root.render(<App />));
flushSync(() => host.querySelector("button")!.click());
console.log(host.textContent, side.textContent, side.title);
flushSync(() => root.unmount());
console.log(host.childNodes.length, side.childNodes.length);
''')
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 page / "client"])
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    (work / "reactdom.txt").write_text("1 side 1 effect 1\n0 0\n")
    browser = run(["node", DRIVER, work, "reactdom"])
    return browser.stderr[-1200:] if browser.returncode else ""


def dom_classes(work):
    """Classes whose instances find their prototype by kind, in a page with a DOM."""
    page = work / "domclasses"
    page.mkdir()
    source = work / "domclasses.ts"
    source.write_text('''class Counter {
  count = 0;
  label: string;
  static made = 0;
  static shared = new Counter("shared");
  constructor(label: string) { this.label = label; Counter.made++; }
  bump(): number { return ++this.count; }
  get text(): string { return this.label + " " + this.count; }
}
class Labelled extends Counter { get text(): string { return "[" + super.text + "]"; } }
const host = document.createElement("div");
const a = new Counter("a"), b = new Labelled("b");
const button = document.createElement("button");
button.addEventListener("click", () => { a.bump(); b.bump(); b.bump(); });
host.appendChild(button);
button.click();
host.title = a.text + "|" + b.text;
console.log(host.title, Counter.made, Object.getPrototypeOf(a) === Counter.prototype,
            b instanceof Counter, Object.keys(a).join(","));
''')
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 page / "client"])
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    (work / "domclasses.txt").write_text("a 1|[b 2] 3 true true count,label\n")
    browser = run(["node", DRIVER, work, "domclasses"])
    return browser.stderr[-1200:] if browser.returncode else ""


def react_window(work):
    """A window of ziran/react in a page. Computed keys are bindings of the view."""
    page = work / "reactwindow"
    page.mkdir()
    source = work / "reactwindow.tsx"
    source.write_text(f'''import {{ createRoot, useEffect }} from "{ROOT}/modules/react/index.c";
function App() {{
  const key = "A" + String(1);
  useEffect(() => {{ console.log("mounted", key); }}, []);
  return <div>{{["p", "q"].map((v) => <p key={{v + key}}>{{v}}</p>)}}<p key={{key}}>x</p></div>;
}}
const render = createRoot(App);
export default <window title="Keys">{{render()}}</window>;
''')
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 page / "client"])
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    (work / "reactwindow.txt").write_text("mounted A1\n")
    browser = run(["node", DRIVER, work, "reactwindow"])
    return browser.stderr[-1200:] if browser.returncode else ""


def window_timers(work):
    """Timers and animation frames of a window in a page, as tests/window-timers.py
    checks them natively."""
    expected = {"main": "microtask\ninterval\nframe\ntimeout last\n",
                "clock": "clock runs\n",
                "frames": "first true\njob\nsecond\nthird\nnext\nTypeError\n"}
    for name, text in expected.items():
        page = work / ("timers" + name)
        page.mkdir()
        built = run([tool("ziran-compile"), "build", ROOT / f"tests/window-timers/{name}.tsx",
                     "--target", "web", "-o", page / "client"])
        if built.returncode:
            return f"{name}: web build failed:\n{built.stderr[-600:]}"
        (work / f"timers{name}.txt").write_text(text)
        browser = run(["node", DRIVER, work, "timers" + name])
        if browser.returncode:
            return f"{name}: {browser.stderr[-1200:]}"
    return ""


def awaitables(work):
    """Results that arrive later and queued jobs of C modules, beside the page."""
    source = work / "awaitables.ts"
    (work / "later.c").write_text("""#include <zx.h>
static Value order;
static void note(Value value) { zxv_append(order, value); }
static void done(Value state, Value value) { note(zx_list(state, value)); }
static void failed(Value state, Value error) { note(zx_list(state, "failed", error)); }
static Value start(void) {
  Value first = zxv_awaitable_new(), second = zxv_awaitable_new();
  zxv_awaitable_react(first, zxv_callback(done), zxv_callback(failed), zx("first"));
  zxv_awaitable_react(second, zxv_callback(done), zxv_callback(failed), zx("second"));
  zxv_job_enqueue(zxv_callback(done), zx_list("job", 1));
  note(zx(zxv_awaitable_settle(first, zx_props("then", 5), 0)));
  note(zx(zxv_awaitable_settle(first, zx(6), 1)));
  zxv_awaitable_settle(second, zx("error"), 1);
  return zx_undefined();
}
static void zx_module_init(void) {
  order = zx_array();
  zxv_export("order", order);
  zxv_export("start", zxv_callback(start));
}
""")
    source.write_text("""import { order, start } from "./later.c";
start();
const show = () => document.createElement("p").nodeName + JSON.stringify(order);
console.log(show());
setTimeout(() => console.log(show()), 0);
""")
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 work / "awaitables/client"])
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    (work / "awaitables.txt").write_text(
        'P[1,0]\n'
        'P[1,0,["job",1],["first",{"then":5}],["second","failed","error"]]\n')
    browser = run(["node", DRIVER, work, "awaitables"])
    return browser.stderr[-1200:] if browser.returncode else ""


def no_dom(work):
    """A page that needs the Wasm engine and the DOM must say why it cannot work."""
    page = work / "nodom"
    page.mkdir()
    (work / "words.lua").write_text("return { word = string.rep('a', 2) }\n")
    source = work / "nodom.ts"
    source.write_text("""import words from "./words.lua";
const page = document;
console.log((words as any).word, typeof document, (document as any).other?.());
for (const create of [
  () => (page as any)["create" + ["Element"]]("div"),
  () => (page as any)["create" + ["TextNode"]]("text"),
]) {
  try {
    create();
    console.log("created");
  } catch (error) {
    const text = String(error);
    console.log(text.includes("no DOM"), text.includes("<window>"), text.includes("script engine"));
  }
}
""")
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 page / "client"])
    if built.returncode:
        return f"web build failed:\n{built.stderr[-600:]}"
    if not (page / "client.wasm").is_file():
        return "did not select the Wasm C executor"
    (work / "nodom.txt").write_text("aa object undefined\ntrue true true\ntrue true true\n")
    browser = run(["node", DRIVER, work, "nodom"])
    if browser.returncode:
        return browser.stderr[-1200:]
    source.write_text("""import words from "./words.lua";
const page = document;
const make = () => page.createElement("div");
make().title = (words as any).word;
""")
    for env in (ENVIRONMENT, dict(ENVIRONMENT, ZIRAN_WEB_PREVIEW="1")):
        built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                     work / "nodombuild/client"], env=env)
        if not built.returncode or not re.search(
                r"creates elements with document, but [A-Z_, ]+ exist only in", built.stderr):
            return f"built a page that cannot work: {built.stderr[-600:]}"
    return ""


# One page per construct that a C module or the scheduler carries out. Each uses
# the DOM, so an operation without a browser version stops its build.
PAGES = {
    "identity": ("""const value = function sample() {};
const ctor: Function = value.constructor;
show([ctor === Function, ctor === Object].join());
show([globalThis.globalThis === globalThis, globalThis.Array === Array].join());
show([globalThis.Function === ctor, globalThis.String === String].join());
""", "true,false\ntrue,true\ntrue,true\n"),
    "promise": ("""new Promise<string>((done) => setTimeout(() => done("later"), 1))
  .then((text) => show(text))
  .finally(() => show("end"));
""", "later\nend\n"),
    "await": ("""async function main() {
  show(await Promise.all([1, Promise.resolve(2)]).then((all) => all.join()));
  try {
    await Promise.reject(new Error("no"));
  } catch (error) {
    show((error as Error).message);
  }
}
main();
""", "1,2\nno\n"),
    "asynciteration": ("""async function* count() {
  for (let i = 0; i < 3; i++) {
    yield await Promise.resolve(i);
  }
}
(async () => {
  for await (const i of count()) show("item " + i);
  show(String((await Array.fromAsync([1, Promise.resolve(2), 3])).length));
})();
""", "item 0\nitem 1\nitem 2\n3\n"),
    "collections": ("""const map = new Map([["a", 1], ["b", 2]]);
const set = new Set([1, 2, 2]);
map.set("c", set.size);
map.forEach((value, key) => show(key + value));
show([...set].join() + set.has(2) + map.delete("a") + map.size);
show([...set.union(new Set([3]))].join());
""", "a1\nb2\nc2\n1,2truetrue2\n1,2,3\n"),
    "generator": ("""function* steps(): Generator<number, string, any> {
  const got = yield 1;
  yield got * 2;
  return "done";
}
const run = steps();
show(run.next().value + "," + run.next(4).value + "," + run.next().value);
show([...steps()].length + "");
""", "1,8,done\n2\n"),
}


def construct_page(work, name, env, *, preview=False):
    text, expected = PAGES[name]
    label = ("preview" if preview else "") + "page" + name
    source = work / f"{label}.ts"
    source.write_text("""const list = document.createElement("ul");
function show(text: string) {
  const item = document.createElement("li");
  item.append(document.createTextNode(text));
  list.append(item);
  console.log(list.lastElementChild!.textContent);
}
""" + text)
    built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                 work / label / "client"], env=env)
    if built.returncode:
        return f"{name}: web build failed:\n{built.stderr[-600:]}"
    (work / f"{label}.txt").write_text(expected)
    browser = run(["node", DRIVER, work, label])
    return f"{name}: {browser.stderr[-1200:]}" if browser.returncode else ""


def parser_previews(work):
    """Switch from a console preview to parsers that never import html.document."""
    label = "parserpreview"
    source = work / f"{label}.js"
    preview = dict(ENVIRONMENT, ZIRAN_WEB_PREVIEW="1")
    for expression, expected in [
        ("6 * 7", "42"),
        ("new DOMParser().parseFromString('<tree/>', 'text/xml').documentElement.tagName", "tree"),
        ("Document.parseHTMLUnsafe('<p>leaf</p>').body.textContent", "leaf"),
    ]:
        source.write_text(f"console.log({expression});\n")
        built = run([tool("ziran-compile"), "build", source, "--target", "web", "-o",
                     work / label / "client"], env=preview)
        if built.returncode:
            return f"{expression}: web build failed:\n{built.stderr[-600:]}"
        (work / f"{label}.txt").write_text(expected)
        browser = run(["node", DRIVER, work, label])
        if browser.returncode:
            return f"{expression}: {browser.stderr[-1200:]}"
    return ""


def construct_pages(work):
    workers, env = web_workers(len(PAGES), ENVIRONMENT)
    with ThreadPoolExecutor(workers) as pool:
        failures = pool.map(lambda name: construct_page(work, name, env), PAGES)
        return "\n".join(filter(None, failures))


def main():
    chosen = set(sys.argv[1:])
    if chosen == {"--operations"}:
        with tempfile.TemporaryDirectory(prefix="web-operations-") as folder:
            failure = browser_operations(Path(folder).resolve()) or missing_operations()
        if failure:
            raise SystemExit("FAIL " + failure)
        print("PASS every operation outside Lua has a browser version")
        return
    programs = {name: ("lua", text) for name, text in LUA.items()} | OTHERS
    if chosen - set(programs):
        raise SystemExit(f"Unknown programs: {sorted(chosen - set(programs))}")
    with tempfile.TemporaryDirectory(prefix="web-programs-") as folder:
        work = Path(folder).resolve()
        jobs = []
        for name, (kind, text) in programs.items():
            source = work / f"{name}.{kind}"
            source.write_text(text)
            if not chosen or name in chosen:
                jobs.append((name, source, work))
        # The first build of each executor fills the shared cache.
        workers, env = web_workers(len(jobs), ENVIRONMENT)
        with ThreadPoolExecutor(workers) as pool:
            results = [(job[0], pool.submit(check, *job, env)) for job in jobs]
            failures = [(name, result.result()) for name, result in results if result.result()]
        if not chosen:
            for label, failure in (("operation lists", browser_operations(work)),
                                   ("missing operations", missing_operations()),
                                   ("byte strings", byte_string_sources()),
                                   ("React DOM", react_dom(work)),
                                   ("classes in a page with DOM", dom_classes(work)),
                                   ("React window", react_window(work)),
                                   ("window timers", window_timers(work)),
                                   ("awaitables", awaitables(work)),
                                   ("page without DOM", no_dom(work)),
                                   ("parser previews", parser_previews(work)),
                                   ("pages by construct", construct_pages(work))):
                if failure:
                    failures.append((label, failure))
            preview = dict(ENVIRONMENT, ZIRAN_WEB_PREVIEW="1")
            for name in ("typescript", "joining", "coroutines"):
                kind, text = programs[name]
                source = work / f"preview{name}.{kind}"
                source.write_text(text)
                failure = check("preview" + name, source, work, preview, preview=True)
                if failure:
                    failures.append(("preview of " + name, failure))
            failure = construct_page(work, "generator", preview, preview=True)
            if failure:
                failures.append(("preview of a page", failure))
            env = dict(ENVIRONMENT, EMCC=str(work / "missing-emcc"), ZIRAN_WEB_ENGINE="build")
            built = run([tool("ziran-compile"), "build", work / "joining.lua", "--target", "web",
                         "-o", work / "none"], env=env)
            if not built.returncode or "Emscripten compiler not found" not in built.stderr:
                failures.append(("without emcc", f"exit {built.returncode}: {built.stderr[-300:]}"))
    for name, text in failures:
        print(f"FAIL {name}: {text}", file=sys.stderr)
    if failures:
        raise SystemExit(f"FAIL: {len(failures)} web program checks")
    print(f"PASS {len(jobs)} programs print the same in Chromium and natively")


if __name__ == "__main__":
    main()
