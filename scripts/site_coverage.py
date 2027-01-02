"""Capture and hash the SDK inputs used for coverage measurements."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/packages'))
import sdk_modules

PY_LIB_SUITES = {
    "re", "pathlib", "collections", "datetime", "struct",
    "random", "requests", "numpy", "itertools", "argparse", "tkinter",
}

SPREADSHEET_FORMATS = ('gnumeric', 'ods', 'xlsx')


def pinned_files(repo, revision, prefix='', *, requested=None):
    """Index committed blobs by SDK path, following only pins in the requested tree."""
    files = {}
    tree = subprocess.check_output(['git', 'ls-tree', '-rz', revision], cwd=ROOT / repo)
    for entry in tree.split(b'\0'):
        if not entry:
            continue
        metadata, path = entry.decode().split('\t', 1)
        mode, kind, oid = metadata.split()
        if kind == 'commit':
            child = repo + '/' + path
            if requested is not None and not any(p.startswith(child + '/') for p in requested):
                continue
            if path.startswith(prefix) or prefix.startswith(path + '/'):
                if not (ROOT / child / '.git').exists():
                    raise ValueError(f'Missing coverage repository {child}')
                remaining = '' if path.startswith(prefix) else prefix[len(path) + 1:]
                files.update(pinned_files(child, oid, remaining, requested=requested))
        elif path.startswith(prefix):
            files[repo + '/' + path] = (repo, revision, path, mode, oid)
    return files


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode().strip()


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def make_dependencies(*args, expected_target=None):
    text = subprocess.check_output(["make", "-s", "--no-print-directory", *args], cwd=ROOT, text=True)
    files = set()
    for rule in text.replace("\\\n", " ").splitlines():
        target, separator, sources = rule.partition(":")
        if not separator or not target or (expected_target is not None and target != expected_target):
            raise ValueError(f"Invalid coverage dependency: {rule}")
        files.update(os.path.normpath(p) for p in shlex.split(sources))
    return files


def runner_inputs(*, python=False):
    # Follow the builds used by both coverage drivers. In particular a new
    # provider header must be staged even before its repository tracks it.
    makefile = "tests/coverage/inputs.mk"
    target = "coverage-python-inputs" if python else "coverage-runner-inputs"
    paths = make_dependencies("-f", "Makefile", "-f", makefile, target)
    paths.remove("web-library.inc")
    paths.update({makefile, "tools/web-library.py"})
    return paths


def javascript_inputs():
    compiler = make_dependencies("ziran-compiler-inputs", expected_target="ziran-compile")
    paths = runner_inputs()
    # The JavaScript API worker stages the HTTP/3 companion for WebTransport.
    paths.update(f"src/ui/html/webtransport/{name}" for name in ("bridge.go", "go.mod", "go.sum"))
    # Read esbuild's actual input graph, including the pinned installed reference
    # modules. No generated bundle or metafile is written to the checkout.
    script = r"""
      import {buildSync} from 'esbuild';
      const options = {bundle:true, write:false, metafile:true, logLevel:'silent'};
      const worker = buildSync({...options, entryPoints:['tests/coverage/conformance/execute.ts'], platform:'node', format:'esm'});
      const reference = buildSync({...options, entryPoints:['tests/coverage/conformance/reference.cjs'], format:'iife'});
      const engine262 = buildSync({...options, entryPoints:['tests/coverage/conformance/engine262.ts'], platform:'node', format:'esm'});
      console.log(JSON.stringify([worker, reference, engine262].flatMap(build=>Object.keys(build.metafile.inputs)).filter(path=>path!=='<stdin>')));
    """
    paths.update(json.loads(subprocess.check_output(
        ["node", "--input-type=module", "-e", script], cwd=ROOT, text=True)))
    # Compiler dependency lists can spell the same header via multiple ../ paths.
    return compiler, {os.path.normpath(path) for path in paths}


# The collections of java.util, which a Java program compiles like its own sources.
JAVA_LIBRARY = "src/compiler/frontends/java/library"


def java_helpers():
    """The TypeScript files that the modules of Java programs share."""
    jvm = "src/compiler/shared/jvm"
    return {*(str(path.relative_to(ROOT)) for path in (ROOT / "src/compiler/frontends/java").glob("*.ts")),
            *directory_inputs(ROOT, "src/compiler/frontends/java/runtime"),
            *(path for path in directory_inputs(ROOT, jvm) if path.endswith(".ts"))}


# What a module tells the Java frontend about its classes.
JAVA_TABLES = ("java.bindings", "java.types")


def compiler_sources(name):
    # Use the same preprocessor inputs as the package publisher. The compiler
    # also opens the selected language's SDK files at program compile time.
    paths = make_dependencies("ziran-compiler-inputs", expected_target="ziran-compile")
    # Headless drivers link the SDK HTML parser. Follow the actual
    # includes, including the shared text implementation, without pulling in
    # the separate DOM provider, host Go compiler or unrelated test programs.
    if name in {'go', 'go-stdlib', 'java', 'python', 'typescript'} or name in PY_LIB_SUITES:
        paths = {p for p in paths if p.startswith(('src/', 'modules/'))}
    else:
        paths = {p for p in paths if p.startswith("src/compiler/")}
    if not any(p.startswith('src/compiler/') for p in paths):
        raise ValueError("Missing compiler dependencies")
    paths.add("src/compiler/tools/sources.list")
    paths.update(directory_inputs(ROOT, "src/compiler/frontends/c99/include"))
    if name == "java" or name in PY_LIB_SUITES:
        paths.add("src/compiler/shared/jvm/tables.bin")
    if name == "java":
        paths.update({"src/compiler/frontends/java/files.c", "src/compiler/frontends/java/console.c",
                      "src/compiler/frontends/java/numeric.c", "src/compiler/frontends/java/host.c",
                      "src/compiler/frontends/java/zip.c",
                      "src/compiler/shared/jvm/calendar.c"})
        paths.update(directory_inputs(ROOT, JAVA_LIBRARY))
        paths.update(java_helpers())
    return paths


def python_library_sources(compiler, *, sdk_headers_only=False):
    # Imports resolve to packages, so freeze whole packages: those the compiler
    # names itself and everything their manifests depend on. The compiler reads
    # the same manifests, so there is no separate import list to maintain.
    modules = ROOT / "modules"
    named = set()
    for path in compiler:
        # Compiler implementation imports, not dependencies of its linked host.
        if not path.startswith("src/compiler/"):
            continue
        file = ROOT / path
        if file.suffix in {".c", ".h"}:
            text = file.read_text()
            named.update(re.findall(r'"([\w-]+)/[\w./-]+"', text))
            # C99 SDK headers can import other modules at program compile time.
            # Host #includes belong to the compiler's own dependency graph.
            if not sdk_headers_only or path.startswith('src/compiler/frontends/c99/include/'):
                named.update(re.findall(r'#include\s+"(?:\.\./)+modules/([\w-]+)/', text))
    pending = [name for name in named if (modules / name / "zx-package.json").is_file()]
    if "python" not in pending:
        raise ValueError("The compiler sources name no Python library package")
    yield from package_sources(pending)


def package_names(packages):
    """Walk package manifests, including cyclic dependency graphs, once per package."""
    modules = ROOT / "modules"
    pending = list(packages)
    seen = set()
    while pending:
        package = pending.pop()
        if package in seen:
            continue
        if not re.fullmatch(r'[A-Za-z0-9_][A-Za-z0-9_.-]*', package):
            raise ValueError(f"Invalid SDK package name: {package!r}")
        seen.add(package)
        manifest = json.loads((modules / package / "zx-package.json").read_text())
        pending.extend(name.removeprefix("ziran/") for name in manifest.get("dependencies", ())
                       if name.startswith("ziran/"))
        yield package


def package_sources(packages):
    modules = ROOT / "modules"
    for package in package_names(packages):
        files = subprocess.check_output(["git", "-C", str(modules / package), "ls-files"], text=True)
        yield from (f"modules/{package}/{file}" for file in files.splitlines()
                    if not file.endswith(".md") and "tests" not in Path(file).parts)


def orphan_bindings(directory):
    """Identify untracked declarations left by a removed ZX build output."""
    candidates = {p for p in directory.glob('*.zx.*')
                  if re.fullmatch(r'.+\.zx\.(?:d\.ts|h|lua|pyi)', p.name)}
    if not candidates:
        return set()
    tracked = set(subprocess.check_output(['git', 'ls-files', '-z', '--', '*.zx.*'],
                                          cwd=directory, text=True).split('\0'))
    outputs = set()
    for path in candidates:
        if path.name in tracked or path.is_symlink() or not path.is_file():
            continue
        if path.with_name(path.name.rsplit('.zx.', 1)[0] + '.zx').exists():
            continue
        with path.open('rb') as stream:
            if re.match(rb'^(?://|/\*|--|#) Generated from the ZX01 image descriptor table\.',
                        stream.read(80)):
                outputs.add(path)
    return outputs


def directory_inputs(root, directory):
    excluded = {'.git', '.kanban', 'build', 'node_modules', '__pycache__'}
    generated = orphan_bindings(root / directory) if directory == 'modules/react' else set()
    for path in (root / directory).rglob('*'):
        relative = path.relative_to(root)
        if path not in generated and excluded.isdisjoint(relative.parts) and path.is_file():
            yield str(relative)


def libgdx_runtime_sources():
    """Files that can still be opened after the compiler and runners are staged."""
    paths = {"examples/gdx/Catch.java", "tools/compiler-cache.py", "tools/native-env",
             "tests/coverage/tsconfig.json",
             "tests/coverage/portable.ts", "tests/coverage/javascript/isolated-window.ts",
             "tools/web-library.py", "tools/runner/sources.py", "tools/runner/register.c",
             "src/compiler/shared/jvm/tables.bin", "src/compiler/frontends/java/numeric.c",
             "src/compiler/frontends/java/files.c", "src/compiler/frontends/java/console.c",
             "src/compiler/frontends/java/zip.c",
             "src/compiler/frontends/java/host.c", "src/compiler/shared/jvm/calendar.c",
             "package.json", "tsconfig.json", "src/accessibility.c", "src/pcre2.c",
             "src/platform/image.h", "src/platform/image_file.h", "src/platform/window.h",
             "modules/color/names.h", "modules/crypto/sha256.h", "modules/tasks/fibers.h"}
    paths.update(java_helpers())
    if (ROOT / "ziran.toml").is_file():
        paths.add("ziran.toml")
    for folder in ("modules/raster", "modules/zip"):
        paths.update(path for path in directory_inputs(ROOT, folder)
                     if path.endswith((".h", ".c")) and "tests" not in Path(path).parts)
    paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
    paths.update(str(p.relative_to(ROOT)) for table in JAVA_TABLES
                 for p in (ROOT / "modules").glob("*/" + table))
    for folder in (JAVA_LIBRARY, "tests/coverage/libgdx", "src/compiler/frontends/c99/include", "src/zx",
                   "src/ui/html", "src/platform/posix", "src/platform/web", "tools/web"):
        paths.update(directory_inputs(ROOT, folder))
    # The Java and TypeScript clients and the independent Lua replay import
    # SDK packages at runtime. Include new, untracked sources that could affect
    # module resolution. Exclude repository administration and unrelated tests.
    for package in package_names(("gdx", "javascript", "lua", "pcre2")):
        for path in directory_inputs(ROOT, "modules/" + package):
            relative = Path(path).parts[2:]
            if package == "pcre2" and relative != ("zx-package.json",) and not (
                    relative[0] in {"src", "ziran"}
                    and path.endswith((".c", ".h", ".inc", ".h.generic", ".c.dist"))):
                continue
            if (not {".gitea", ".github", "tests"}.isdisjoint(relative)
                    or relative[-1] in {".gitignore", ".gitattributes", "LICENSE"}
                    or path.endswith(".md")):
                continue
            paths.add(path)
    return paths


def libgdx_sources():
    """Capture the compiler's actual build inputs as well as the live SDK files."""
    build = {"tools/ziran-cc.sh", "zx-runner/desktop.mk", "zx-runner/hosts.mk", "zx-runtime/portable.mk",
             "src/ui/graphical.mk", "modules/audio/tests/stubs/aaudio/AAudio.h"}
    # tools/web/host-cache.ts reads all header candidates on a cache miss,
    # including headers outside the native compiler's dependency list.
    build.update(path for path in directory_inputs(ROOT, "src") if path.endswith((".h", ".inc", ".def")))
    build.update(str(p.relative_to(ROOT)) for p in (ROOT / "src/compiler/frontends").glob("*/frontend.mk"))
    return build | compiler_sources("java") | libgdx_runtime_sources()


def capture(name):
    paths = {"Makefile", "package.json", "package-lock.json", "ziran",
             "tests/coverage/run.ts", "tests/coverage/compiler.ts", "tests/coverage/scoring.ts",
             "tests/coverage/inventory.schema.json", "tests/coverage/README.md",
             "scripts/site_coverage.py", "modules/crypto/sha256.h"}
    directories = [f"tests/coverage/{name}"]
    compiler = (compiler_sources(name) if name in {"c", "java", "python", "typescript", "go", "go-stdlib"}
                or name in PY_LIB_SUITES else None)
    if name == "java":
        # The measurement reads generated inventories and TS fixtures. The JDK
        # extractors and the separate saved-result verifier have their own inputs.
        directory = directories.pop()
        paths.update(file for file in directory_inputs(ROOT, directory)
                     if file.endswith((".ts", ".tsv", ".json"))
                     and not file.endswith(".test.ts")
                     and Path(file).name not in {"binary.ts", "constants.ts", "numeric.ts"})
    if name in {'go', 'go-stdlib'}:
        # The lowered Go programs also import these value operations at link time.
        paths.update('modules/javascript/' + file for file in (
            'zx-package.json', 'parents.c', 'string-number.c', 'operands.c', 'operators.c'))
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / 'modules/javascript').glob('*.h'))
    if name == "go-stdlib":
        paths.update({"modules/bytes/bytes.c", "modules/bytes/bytes.c.d.ts", "modules/bytes/ziran_bytes.h"})
        paths.update(f"modules/process/{file}" for file in ("streams.c", "system.c", "inspection.c", "facts.h", "arguments.h",
            "file-host.h", "path-host.h", "command-host.c", "service.json", "descriptor-ops.h",
            "child-host.h", "child-ops.h", "node-descriptors.c"))
        paths.update(f"modules/json/{file}" for file in ("reader.c", "reader.c.d.ts", "reader.d.ts",
            "reader.h", "tree.h", "strings.h", "scan.h", "bytes.h"))
        paths.update({"modules/text/rope.h", "modules/text/encoding.h"})
        paths.update({"tools/native-env", "tools/runner/register.c", "tools/runner/sources.py", "src/platform/posix/node-host.ts"})
        paths.update(f"modules/time/{file}" for file in ("clock-host.c", "clock-host.h", "zone-file.h", "native.json",
            "gregorian.h", "tzif.h", "zone.h", "instants.c", "clock.c", "clock.c.d.ts", "clock.d.ts"))
        paths.update({"modules/math/special.c", "modules/math/special.h", "modules/math/ziran_bessel.h"})
    if name == 'typescript' or (name == 'javascript' and (ROOT / 'tests/coverage/console.ts').exists()):
        paths.update({'tests/coverage/console.ts', 'tests/coverage/web-engine.ts'})
    if name in SPREADSHEET_FORMATS:
        directories += ["tests/coverage/standards", "modules/gnumeric"]
        paths.update({"modules/formula/decimal.h", "tools/native-env", "tools/compiler-cache.py"})
        paths.update(f"modules/process/{file}" for file in
                     ("native.json", "process.ts", "process.c", "arguments.h", "zx-package.json"))
    if name == "ip":
        paths.update({"tests/coverage/standards/run.ts", "tests/coverage/standards/lua-portable.ts", "tests/coverage/json/cases.ts", "tests/coverage/xml/cases.ts"})
    if name in {"json", "xml"}:
        directories += ["tests/coverage/standards", "tests/coverage/json"]
    if name in {"ip", "json", "xml"}:
        directories.append("modules/host")
        paths.update({"tests/coverage/freeze.ts", "tests/coverage/native.ts",
                      "tests/coverage/portable.ts", "tools/web/reader.c",
                      "tools/native-env", "tools/compiler-cache.py"})
    if name in {"ip", "tcpip"}:
        paths.add("tests/coverage/network_inventories.py")
    if name == "tcpip":
        directories += ["modules/tcpip", "tools/runner"]
    if name == "ip":
        directories.append("modules/ip")
    if name in {"json", "ip"}:
        paths.add("modules/text/rope.h")
        directories += ["modules/math", "modules/json", "tools/runner",
                        "tools/web", "src/platform/web"]
    if name in {"direct2d", "raylib", "raygui"}:
        paths.add("tests/coverage/graphics.ts")
    if name in {"raylib", "raygui"}:
        directories.append("modules/raylib")
        paths.update({"modules/bytes/binary.h", "modules/bytes/ziran_bytes.h", "modules/bytes/ieee754.h",
                      "modules/crypto/digest32.h", "modules/crypto/ziran_crypto.h"})
        paths.update({"modules/raster/encode.h", "modules/raster/gif.h", "modules/raster/truetype.h"})
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        directories += ["tools/runner", "tools/web"]
        paths.add("tools/native-env")
    if name in {"raylib", "raygui", "javascript", "typescript", "react", "cui", "love", "mui", "x-charts"}:
        # Browser probes load the installed driver at run time.
        paths.update(str(p.relative_to(ROOT)) for p in
                     (ROOT / "node_modules/playwright-core/lib").rglob("*") if p.is_file())
        paths.add("node_modules/playwright-core/package.json")
        paths.add("node_modules/playwright-core/index.js")
    if name == "raylib":
        directories += ["modules/audio", "modules/files"]
        # The window provider includes the X11 device implementation directly.
        paths.update({"src/platform/x11/gpu.c", "src/platform/x11/gpu.h", "src/platform/x11/present.h"})
    if name == "raygui":
        paths.update({"tests/coverage/raylib/run.ts", "tests/coverage/raylib/reference.py",
                      "tests/coverage/raylib/browser.ts"})
    if name == "direct2d":
        directories.append("modules/direct2d")
    if name == "java":
        paths.update({"tools/web/reader.mjs", "tools/web/reader.flags"})
    if name in {"java", "kotlin"}:
        paths.add("modules/time/gregorian.h")
        # The Java archive helper includes both codec implementations directly.
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        # Java reads module bindings and lazily links value helpers. Larger SDK
        # probes also pull in operators and the RegExp implementation.
        paths.update(str(p.relative_to(ROOT)) for table in JAVA_TABLES
                     for p in (ROOT / "modules").glob("*/" + table))
        paths.add("modules/javascript/zx-package.json")
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules/javascript").iterdir()
                     if p.suffix in {".c", ".h"})
    if name in {"python", "typescript"}:
        build_inputs = {p for p in compiler if p.startswith('modules/')}
        compiler = compiler - build_inputs
        paths.update(runner_inputs(python=name == "python"))
    if name == "python":
        paths.update({"modules/csv/csv.c", "tools/runner/sources.py", "tools/runner/register.c", "tools/native-env"})
        # Programs that need the C executor on the web run as a built page.
        directories.extend(["tools/web", "modules/pcre2/ziran", "modules/pcre2/src"])
        paths.update({"tests/zx-image/web_browser.mjs", "tests/coverage/web-engine.ts",
                      "tools/apps/service/apps/web.ts",
                      "src/platform/window.h", "src/platform/image.h", "src/platform/image_file.h",
                      "src/pcre2.c"})
        paths.update({"modules/text/unicode.h", "modules/text/zx-package.json"})
        paths.update({"modules/bytes/utf8.h", "modules/crypto/sha512.h"})
        paths.update("modules/http/" + source for source in (
            "service.json", "protocol.c", "protocol.h", "request.h", "validation.h", "curl.c"))
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        paths.update("modules/process/" + source for source in (
            "arguments.h", "command-host.c", "command-web.ts", "file-host.h", "service.json"))
        paths.update(python_library_sources(compiler, sdk_headers_only=True))
    if name == "javascript":
        directories += ["tests/coverage/conformance", "modules/javascript"]
        # JavaScript consumes the shared behavior tables and the independent
        # reference emitter. The portable API worker also hosts DOM programs.
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "tests/coverage/typescript").glob("*.ts"))
        paths.update({"tests/coverage/portable.ts", "node_modules/playwright-core/browsers.json",
                      "node_modules/typescript-reference/package.json", "node_modules/typescript-reference/lib/tsc.js"})
    if name in {"html", "react", "typescript", "cui", "love", "mui", "x-charts"}:
        # The compiler builds the shared parser through src/ui/html wrappers.
        directories.append("modules/text/html")
    if name in {"cui", "love", "mui", "x-charts"}:
        paths.update({"tests/coverage/freeze.ts", "tests/coverage/native.ts"})
    if name in {"react", "typescript", "cui", "love", "mui", "x-charts"}:
        paths.add("node_modules/playwright-core/browsers.json")
    if name == "typescript":
        paths.update({"node_modules/typescript-reference/package.json", "node_modules/typescript-reference/lib/tsc.js"})
        paths.update(["tests/coverage/conformance/adapter.ts", "tests/coverage/conformance/sources.json"])
        # TypeScript also compiles the original sources of the JavaScript API fixtures.
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "tests/coverage/javascript").glob("*.ts"))
    if name in {"typescript", "javascript"}:
        # Both compilers load the ECMAScript library and its transitive C99
        # imports when lowering user programs, after building the host tools.
        paths.update(package_sources(["javascript"]))
        paths.update({"tools/web/reader.mjs", "tools/web/reader.flags"})
        directories.append("src/compiler/frontends/c99/include")
        paths.update({"tests/coverage/conformance/corpus.py", "tools/native-env",
                      "tools/runner/register.c", "tools/runner/sources.py"})
        paths.update(f"modules/time/{file}" for file in ("native.json", "clock-host.c", "clock-host.h",
                                                        "zone-file.h", "tzif.h"))
    if name in {"c", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d", "typescript", "javascript"}:
        paths.add("tests/coverage/freeze.ts")
        if name in {"go", "go-stdlib", "kotlin"}:
            paths.add("tests/coverage/grammar.ts")
    if name in {"c", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d", "typescript", "javascript"}:
        paths.add("tools/web/reader.c")
    if name in {"c", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d", "typescript"}:
        paths.add("tests/coverage/portable.ts")
    if name in {"c", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d", "typescript", "javascript", "three"}:
        paths.update({"tests/coverage/native.ts", "zx-runtime/portable.mk", "zx-runner/desktop.mk"})
    if name in {"c", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d", "typescript", "javascript", "html"}:
        paths.add("tools/compiler-cache.py")
        paths.update(f"modules/host/{file}" for file in ("services.c", "services.h", "c_service.c", "c_service.h"))
    if name in {"c", "java", "kotlin", "go", "go-stdlib", "typescript", "javascript", "python"}:
        # The standard headers include portable kernels through relative paths.
        for module in ("math", "text", "tasks", "bytes", "time", "json"):
            paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules" / module).glob("*.h"))
    if name == "c":
        paths.update({"tests/coverage/python/providers.c", "tools/native-env",
                      "tools/runner/register.c", "tools/runner/sources.py"})
        for module in ("process", "host", "time"):
            paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules" / module).iterdir()
                         if p.suffix in {".c", ".h"} or p.name == "native.json")
    if name in {"html", "react"}:
        paths.update({"tests/coverage/freeze.ts", "tests/coverage/native.ts", "modules/ip/ip.h",
                      "tools/runner/register.c", "tools/runner/sources.py"})
        # Temporal uses the shared native module provider beside the HTML host.
        for module in ("math", "json", "host", "lua", "time"):
            paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules" / module).iterdir()
                         if p.suffix in {".c", ".h"} or p.name == "native.json")
    if name in {"html", "css"}:
        paths.add("tests/coverage/refresh.py")
    if name == "css":
        directories += ["src/ui/css"]
        paths.update(["src/app.h", "src/bundle_format.h", "src/numeric_text.h"])
    elif name in {"marked", "xterm"}:
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/platform/posix", "src/ui/html",
                        "modules/text", "modules/host"]
        paths.update(["tools/compiler-cache.py", "node_modules/typescript/lib/typescript.js"])
        if name == "marked":
            paths.add("tests/coverage/lua/native.ts")
            paths.update(f"node_modules/marked/{file}" for file in
                         ("package.json", "lib/marked.d.ts", "lib/marked.esm.js"))
        else:
            directories.append("modules/terminal")
            paths.update(["modules/ui/components.h", "node_modules/@xterm/xterm/css/xterm.css",
                          "node_modules/@xterm/xterm/src/common/InputHandler.ts",
                          "node_modules/@xterm/xterm/src/common/data/Charsets.ts"])
            for package in ("xterm", "headless"):
                directory = f"node_modules/@xterm/{package}"
                manifest = json.loads((ROOT / directory / "package.json").read_text())
                paths.update(f"{directory}/{file}" for file in
                             ("package.json", manifest["main"], manifest["types"]))
    elif name == "txt":
        paths.update(f"modules/text/{p.name}" for p in (ROOT / "modules/text").iterdir()
                     if p.suffix in {".h", ".c", ".ts", ".json"})
        paths.add("src/compiler/frontends/c99/include/ziran_value.h")
    elif name == "three":
        directories.append("src/platform/posix")
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/ui/html", "modules/three", "modules/host"]
        paths.update(f"modules/math/{header}" for header in (
            "random.h", "ziran_math.h", "ziran_rotation3.h", "ziran_vector.h", "ziran_vector3.h"))
        paths.update(["modules/ui/components.h", "modules/color/ziran_color.h", "tools/compiler-cache.py",
                      "node_modules/three/build/three.module.js", "node_modules/three/build/three.core.js"])
    elif name in {"react", "react-native", "mui", "x-charts", "cui"}:
        paths.add("tools/compiler-cache.py")
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx",
                        "src/platform/web", "src/ui/html", "tools/web",
                        "modules/host"]
        if name == "cui":
            directories.append("modules/cui")
        else:
            paths.add("modules/ui/components.h")
            directories += ["tests/coverage/components", "modules/react"]
        if name == "x-charts":
            directories.append("modules/charts")
            paths.add("node_modules/@mui/x-charts/index.mjs")
        if name == "mui":
            directories.append("modules/mui")
            paths.add("node_modules/@mui/material/index.mjs")
        if name == "react":
            paths.update({"tools/web-library.py", "tools/native-env", "zx-runtime/portable.mk", "zx-runner/desktop.mk"})
            paths.update(package_sources(["javascript"]))
            directories += ["src/platform/posix", "src/ui/css"]
            for package in ("react", "react-dom", "scheduler"):
                paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "node_modules" / package).rglob("*")
                             if p.is_file() and p.suffix in {".js", ".json"})
        if name == "react-native":
            directories.append("src/platform/x11")
            paths.add("tests/coverage/compatibility/exports.json")
    elif name == "rust":
        paths.update({"src/compiler/frontends/rust/build/rust", "build/ziran-compile", "build/ziran-run"})
        directories.append("src/compiler/frontends/rust/tests/programs")
        paths.add("src/compiler/frontends/rust/tests/programs.py")
    elif name == "pascalscript":
        paths.update({"tools/compiler-cache.py", "tools/runner/sources.py", "tools/runner/register.c"})
        directories += ["src/compiler", "src/zx", "src/platform/posix", "modules/host"]
    elif name in {"ip", "tcpip", "java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d"}:
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/ui/html", "src/platform/posix",
                        "src/platform/web", "modules/host"]
    elif name in PY_LIB_SUITES:
        if name in {"pathlib", "numpy", "argparse"}:
            paths.update({"tests/coverage/python/providers.c", "modules/time/clock-host.c",
                          "modules/process/command-host.c"})
        paths.update({"modules/bytes/utf8.h", "modules/crypto/sha512.h"})
        paths.update({"modules/text/unicode.h", "modules/text/zx-package.json"})
        paths.update(python_library_sources(compiler))
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        paths.update(["tests/coverage/native.ts", "tests/coverage/freeze.ts",
                      "tests/coverage/portable.ts", "tools/native-env"])
        directories += ["tests/coverage/pylibs", "src/compiler", "src/zx",
                        "src/ui/html", "src/platform/posix", "modules/host", "modules/lua"]
        if name == "requests":
            directories += ["tools/runner", "modules/http"]
    elif name in {"wgsl", "glsl"}:
        directories.append("tests/coverage/shaders")
        paths.update({"modules/graphics/shader.h", "modules/graphics/shader_program.h",
                      "modules/graphics/glsl.h", "modules/graphics/wgsl.h", "modules/cpp/preprocess.h"})
    elif name == "libgdx":
        directories.clear()  # the live set already includes the suite itself
        paths.update(libgdx_sources())
    elif name == "love":
        paths.discard("tests/coverage/README.md")
        paths.update({"tests/coverage/raylib/drop.c", "tools/private-display",
                      "tools/compiler-cache.py", "tools/native-env"})
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/zx", "src/compiler", "src/platform/web", "tools/web",
                        "modules/love", "modules/math", "modules/audio", "modules/lua", "modules/json",
                        "modules/files", "modules/host", "modules/raster",
                        "modules/bytes", "modules/zip", "modules/crypto", "src/ui/html"]
    elif name == "javascript":
        build_inputs, runtime_inputs = javascript_inputs()
        paths.update(runtime_inputs)
    elif name == "lua":
        paths.update({'zx-runtime/portable.mk', 'zx-runner/desktop.mk', 'tools/compiler-cache.py'})
        paths.update({'tools/native-env', 'tools/runner/register.c', 'tools/runner/sources.py'})
        directories += ['modules/lua', 'modules/math', 'modules/text', 'modules/json']
        # Pure Lua links the compiler and non-UI runtime, not native UI layout.
        # Keep the HTML parser because it is part of the compiler executable,
        # and the host module because the production ZX runner links it.
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/platform/posix",
                        "src/platform/web", "src/ui/html", "tools/web",
                        "modules/host"]
    else:
        directories += ["src"]
    if name in {"cui", "love", "mui", "x-charts"}:
        # These apps use the browser DOM. The compiler links HTML_DOCUMENT_SRCS,
        # while dom.c and its private headers belong to the separate zx-html.so.
        directories.remove("src/ui/html")
        paths.update(p for p in directory_inputs(ROOT, "src/ui/html")
                     if not re.fullmatch(r"src/ui/html/(?:dom\w*\.[ch]|css_host\.c|provider\.c)", p))
        # The web engine always links the JSON host (tools/web/natives.ts).
        if "modules/json" not in directories:
            directories.append("modules/json")
    if name in {'go', 'go-stdlib', 'java'} or name in PY_LIB_SUITES:
        directories.remove('src/ui/html')  # compiler_sources includes the linked parser
    for directory in directories:
        if name == "c" and directory == "src":
            # compiler_sources lists the compiler's files without the tests of every language.
            paths.update(p for p in directory_inputs(ROOT, directory) if not p.startswith("src/compiler/"))
        elif compiler is None or directory != "src/compiler":
            paths.update(directory_inputs(ROOT, directory))
    if compiler is not None:
        paths.update(compiler)
    if name in {"mui", "x-charts"}:
        # The browser probes import React and React DOM. The separate native
        # entry and its private headers are compiled only for React Native.
        paths = {p for p in paths if not re.fullmatch(
            r"modules/react/native(?:\.c|\.d\.ts|\.css|_\w+\.h)", p)}
    if name in {"ip", "tcpip", "re", "requests"}:
        # These programs are headless. ZX_RUN_SRCS links timers, while the
        # other UI implementations belong to ZX_WINDOW_SRCS and web views.
        # Retain headers, including headers used by the native linker.
        paths = {p for p in paths if not p.startswith("src/zx/ui/")
                 or not p.endswith(".c") or p == "src/zx/ui/timers.c"}
    if name in {"love", "lua"}:
        paths = {p for p in paths if not p.startswith("src/zx/ui/")}
        if name == "lua":
            paths.add("src/zx/ui/timers.c")
    if name in {"javascript", "python", "typescript"}:
        # Keep the entire compiler graph in the capture. Once the compiler and
        # SDK import tree have been sealed, only the modules used by another
        # target or probe must still match the checkout. Subtract those after
        # collecting every runtime, fixture, package and driver dependency.
        result = capture_inputs(name, paths | build_inputs)
        result["compiler_modules"] = sorted(path for path in build_inputs - paths
                                            if path.startswith("modules/"))
        return result
    return capture_inputs(name, paths)


def capture_inputs(name, paths):
    commit = git("rev-parse", "HEAD")
    sources = {}
    origins = {}
    mounts = []
    module_roots = {'/'.join(path.split('/', 2)[:2])
                    for path in paths if path.startswith('modules/') and path.count('/') >= 2}
    pins = sdk_modules.committed(ROOT, commit) if module_roots else {}
    for repo in ('src/compiler', 'src/ui', 'src/platform', 'zx-runner', 'zx-runtime', 'tests/coverage', *sorted(module_roots)):
        if any(path.startswith(repo + '/') for path in paths):
            if repo in module_roots:
                pin = pins.get(repo[8:])
            else:
                entry = git('ls-tree', commit, '--', repo)
                pin = entry.split()[2] if entry.startswith('160000 commit ') else None
            if pin:
                mounts.append(repo + '/')
                sources.update(pinned_files(repo, pin, requested=paths))
    modified = set(git("diff", commit, "--name-only").splitlines())
    tracked = set(git("ls-files").splitlines())
    inputs = []
    for p in sorted(paths):
        if p.startswith(tuple(mounts)):
            file = ROOT / p
            data = file.read_bytes()
            item = dict(path=p, sha256=hashlib.sha256(data).hexdigest(), modified=True, tracked=p in sources)
            if p in sources:
                repo, pin, relative, mode, oid = sources[p]
                # Compare the same bytes we captured, even if a checkout moved past its pin.
                blob = hashlib.sha1(f"blob {len(data)}\0".encode(), usedforsecurity=False)
                blob.update(data)
                live_mode = "100755" if file.stat().st_mode & 0o100 else "100644"
                clean = not file.is_symlink() and mode == live_mode and blob.hexdigest() == oid
                if repo == 'src/platform' and mode == '120000' and file.is_symlink():
                    link = os.readlink(file)
                    for target in ('zx-runner', 'zx-runtime'):
                        if link != os.path.relpath(Path(target) / p, Path(p).parent):
                            continue
                        if git('-C', repo, 'cat-file', 'blob', oid) != link:
                            break
                        pin = git('rev-parse', commit + ':' + target)
                        clean = git('-C', target, 'ls-tree', pin, '--', p) == f'{live_mode} blob {blob.hexdigest()}\t{p}'
                        repo, relative = target, p
                        break
                if clean:
                    if repo not in origins:
                        origins[repo] = git("-C", repo, "config", "--get", "remote.origin.url").removesuffix(".git")
                    origin = origins[repo]
                    if not origin.startswith("https://git.waozi.xyz/"):
                        raise ValueError(f"Unexpected source origin: {origin}")
                    item.update(modified=False, source_url=f"{origin}/src/commit/{pin}/{relative}")
            inputs.append(item)
            continue
        item = {"path": p, "sha256": digest(ROOT / p),
                "modified": p in modified or p not in tracked, "tracked": p in tracked}
        inputs.append(item)
    return {"suite": name, "commit": commit, "inputs": inputs}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['capture'])
    parser.add_argument('suite', type=lambda name: name if re.fullmatch(r'[a-z0-9-]+', name) else parser.error('Invalid suite name'))
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.resolve().is_relative_to(ROOT):
        parser.error('Write measurement inputs outside the checkout')
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(capture(args.suite), indent=2) + '\n')
