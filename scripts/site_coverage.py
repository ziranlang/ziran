#!/usr/bin/env python3
"""Refresh a Coverage suite's chart, evidence and matrix from a local report."""

import argparse
from collections import Counter
from functools import partial
import hashlib
from html import escape
import json
import math
import os
from pathlib import Path
import re
import shlex
import subprocess
from string import Template
from urllib.parse import urljoin

import coverage_evidence as evidence_ui
import site_behavior
import site_linux
import site_android
import site_compatibility
from site_frameworks import DEMOS, FRAMEWORKS, GALLERIES
from site_gallery import CUI_REFERENCE
from site_header import site_header
from site_core_links import consumer_links


ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / "site"
SUITES = {
    "json": ("JSON", "RFC 8259 grammar", "Every named RFC 8259 ABNF rule remains in the inventory. Cases compare accepted and rejected texts and generated values with Node JSON.parse and JSON.stringify. TypeScript, JavaScript, Lua, Python, Java and C call the same portable C99 parser API on the ZX interpreter, portable JavaScript runtime and compiled native runner. Lua uses its production native provider and C/Wasm web bridge. These grammar cases do not establish every prose requirement or each language's standard-library JSON API."),
    "xml": ("XML", "XML 1.0 grammar", "The inventory covers all 85 XML 1.0 Fifth Edition grammar productions, including six historical character rules. TypeScript, JavaScript, Lua, Python, Java and C use the native DOM host. Document cases compare rejection, root name, namespace, text and selected attributes with Chromium DOMParser. Expat supplies the reference for DTD syntax and entity replacement. In-memory external subsets and parsed entities compare acceptance and rejection only. The suite does not load external URLs or measure DTD validity, schemas or other runtimes."),
    "c": ("C99", "C99 frontend", "C99 TC3 section inventory: every leaf section of clauses 5 (environment), 6 (language) and 7 (library). Programs run first with the system C99 compiler. Ziran then checks diagnostics or runs the same program on the ZX interpreter, native executable and portable JavaScript interpreter. Unsupported libraries remain in the inventory. Section coverage does not establish full C99 conformance."),
    "javascript": ("JavaScript", "JavaScript · Test262", "The inventory contains every file eligible for the pinned Test262 strict SameValue adapter, not every ECMAScript feature. Each selected file runs on a pinned reference engine and then as .mjs through Ziran's JavaScript frontend on the ZX interpreter, generated native executable and portable JavaScript interpreter. All three must match the assertion count the reference completed. V8 in the pinned Node judges every file first. Where V8 lacks a proposal or fails the file's own assertions, the pinned JavaScriptCore and then the pinned engine262 establish the count. Compiler rejections are failures. A file no reference engine completes is unresolved and receives no exercised or passing credit. The adapter excludes special flags, includes, negative tests and unsupported harness forms before sampling. Those exclusions are counted below. These strict function-body cases do not establish full script, module or ECMAScript conformance."),
    "typescript": ("TypeScript", "TypeScript frontend", "The pinned TypeScript checker validates syntax and library usage. Type checks compare valid and invalid programs. Executable cases also compare ZX, native and portable output with the reference."),
    "python": ("Python", "Python 3.13 compatibility", "This inventory combines 92 abstract grammar alternatives, public builtins, top-level standard library names, Tkinter and ttk exports, and four selected packages. Each entry has equal weight. An untested entry earns no passing credit. A passing row means its listed examples matched CPython output. It makes no claim about untested methods or inputs. Tk examples use a private Linux display and run on the ZX interpreter and native executable. Other examples also require the portable JavaScript interpreter. The compiler uses CPython to parse the source. Saved images run independently."),
    "java": ("Java", "Java source frontend", "The inventory counts the most specific sections of chapters 3–18 of the Java SE 21 Language Specification. Each example runs on a reference JDK. Ziran compiles the same source to ZX and compares output on the ZX interpreter, portable JavaScript interpreter and native executable. A passing example covers only the behavior it exercises. The Java class library and libGDX API are outside this score."),
    "lua": ("Lua", "Lua frontend", "Cases compare the official Lua 5.1.5 interpreter with the C ZX interpreter, generated native executable and browser C/Wasm runtime. A case passes only when all measured backends agree."),
    "libgdx": ("libGDX", "libGDX core API", "The inventory counts declared public classes, nested types, constructors, fields and method signatures in libGDX core. Each case compares Java and TypeScript compiled to ZX against upstream Java. Passing cases exercise the listed inputs only. The API score excludes rendering, platform backends, Java language conformance and extensions."),
    "raygui": ("raygui", "raygui C API", "The inventory counts every public RAYGUIAPI function in raygui 5.0. A C99 program compares style, state, controls and offscreen rendering against the official header and raylib 6.2. The same program compiles to one ZX image and runs on the interpreter, portable JavaScript, packaged Chromium and native executable. Browser controls compare state and rendered pixels against the pinned reference. Each passing case covers its listed inputs."),
    "direct2d": ("Direct2D", "Direct2D and DirectWrite C API", "The inventory counts exported functions and methods declared by the Direct2D 1.0 and DirectWrite 1.0 C interfaces in the pinned MinGW-w64 headers. Inherited methods count once, under their declaring interface. One C99 program runs against the system Direct2D on Windows, whose observations are recorded and pinned by hash, and against the portable Ziran module. Each result must agree on the ZX interpreter, portable JavaScript interpreter and native executable. Geometry areas and lengths are rounded to whole units and other floating-point values to thousandths. Drawings into WIC bitmaps compare nonempty pixel bounds, coverage, centroid and mean color. These cases do not verify windows, text layout or glyph rendering. Each passing case covers only its listed inputs."),
    "raylib": ("raylib", "raylib C API", "The inventory counts every RLAPI function in raylib 6.2. C99 programs run against the official Linux x86-64 release and the portable Ziran module. Graphics cases must agree on the ZX interpreter, portable JavaScript interpreter, packaged Chromium and native executable. Separate audio cases use the real Audio service on ZX and native, and a packaged application in private Chromium with trusted keyboard activation and the real AudioContext. Audio cases also compare final-mix callback order and removal of duplicate processors. Vector components are rounded to thousandths. Image cases compare dimensions, format and pixel checksums. Rotation compares channel totals within a rounding tolerance. Offscreen drawings compare nonempty pixel bounds, coverage, centroid and mean color with a private X11 reference. Input cases use automation events on a private 1280 × 1024 X11 display and compare keyboard labels, cursor transitions and presented pixels with packaged Chromium and Linux windows. Managed-window cases use a private 480 × 320 Xfwm display and packaged Chromium to compare maximize, minimize, restore, fullscreen and borderless behavior, including the browser fullscreen element and drawing buffer. OpenURL compares real loopback requests from isolated native Chromium launches and packaged web tabs, including the absence of a tab opener. Window cases also compare controller mappings, monitor names and UTF-8 clipboard text with independent readback. These cases do not verify physical speaker output or GPU acceleration. Each passing case covers only its listed inputs."),
    "love": ("LÖVE", "LÖVE API", "Pinned LÖVE 11.5 API functions, callbacks, declared object methods and enum values across all modules. Compiled Lua exercises the C implementation on native Linux with private Xvfb and in headless Chromium with the browser C/Wasm and WebGL providers. Cases pass only when both backends pass. Unsupported APIs stay in the denominator. API coverage is separate from Lua language coverage; passing cases do not establish full LÖVE compatibility."),
    "xterm": ("xterm.js", "xterm.js terminal API", "The inventory combines the public declarations of the pinned browser and headless packages with the VT sequences registered by xterm.js. The same C terminal engine handles C, TypeScript and Lua calls. Probes compare buffer cells, control sequences, events, options and interaction results with the upstream terminal in Node or Chromium. Reading an option back measures its value. These tests do not establish visual equivalence or compatibility with every add-on."),
    "marked": ("Marked", "Marked Markdown API", "The inventory covers the pinned Marked module’s exports, public parser, lexer, renderer and extension methods, function properties, grammar and default options. C, TypeScript and Lua call one C implementation. The ZX interpreter and compiled native program must both match upstream Marked on each observation. CommonMark examples supply Markdown inputs for the comparison. The expected HTML comes from Marked."),
    "three": ("Three.js", "Three.js API", "Every named export of the pinned Three.js r180 module is in the inventory, including constants. Cases compare specific constructors, transforms, geometry and material settings with the upstream implementation. Ziran runs the C-backed API in the ZX interpreter and a compiled native executable. Passing a case describes just that operation. Pixel equivalence, add-ons and full class behavior are outside this measurement."),
    "html": ("HTML", "HTML engine", "Cases exercise the native HTML parser, form rules, input models and web APIs. A missing browser global fails its program before dependent calls run. Ten informational sections use document parsing only, with case IDs starting with reference-fragment-. These results do not establish browser conformance."),
    "css": ("CSS", "CSS engine", "Native computed declarations, logical box mappings, selectors, conditions, tokenization, numeric values, animation timing, gradient sampling, border painting and bounded grid track sizing/placement. Paired @supports queries test valid and invalid declarations and selectors. Media queries check recognition independently of device settings. Query results do not establish rendering support."),
    "react": ("React", "React API", "The inventory covers stable public exports of the pinned React production entry. The same TSX component runs with React DOM and as a compiled ZX view in Chromium. The cases exercise state updates, keyed children, reducers, refs, memoization and element helpers. ZX provides its own root binding and component wrapper. A failed import counts as a compiler failure."),
    "mui": ("MUI", "Material UI components", "The inventory covers stable PascalCase default re-exports from the pinned Material UI entry. Chromium compares the same TSX with upstream Material UI and the ZX material module. Cases check selected interactions, accessible roles, element structure and layout. A passing case covers only its tested props and behavior."),
    "cui": ("CUI", "Ziran CUI binding", "The inventory includes every public function in the pinned ziran/cui binding. Headless Chromium runs a compiled ZX view with the CUI software renderer and the browser C/Wasm host. Cases exercise layout, live pixels, named controls, editing, keyboard and pointer actions, ranges, charts and modal focus. This measurement covers the Ziran API in Chromium. It excludes unbound upstream functions and other platforms."),
    "re": ("re", "re (C99)", "Pinned CPython 3.13 re public exports, Pattern and Match methods backed by a single 100% portable C99 engine under modules/python-re/re.c. Cases compare Python, TypeScript, Lua and C callers on ZX and native executables against CPython."),
    "pathlib": ("pathlib", "pathlib & os.path (C99)", "Pinned CPython 3.13 pathlib and posixpath/os.path public exports, Path and PurePosixPath operations backed by portable C99 modules (pathlib.c and os_path.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "collections": ("collections", "collections, heapq & bisect (C99)", "Pinned CPython 3.13 collections (Counter, deque, defaultdict, OrderedDict, namedtuple), heapq and bisect APIs implemented in portable C99 (collections.c, heapq.c, bisect.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "datetime": ("datetime", "datetime (C99)", "Pinned CPython 3.13 datetime public classes (date, time, datetime, timedelta, timezone) and formatting/parsing APIs implemented in portable C99 (datetime.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "struct": ("struct", "struct & base64 (C99)", "Pinned CPython 3.13 struct and base64 binary packing/encoding APIs implemented in portable C99 (struct.c, base64.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "random": ("random", "random & statistics (C99)", "Pinned CPython 3.13 random (MT19937 PRNG) and statistics public APIs implemented in portable C99 (random.c, statistics.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "requests": ("requests", "requests & urllib.parse (C99)", "Pinned Requests 2.32.3 and CPython 3.13 urllib.parse public exports (Request, PreparedRequest, Response, Session, URL parsing/quoting) implemented in portable C99 (requests.c, urllib_parse.c). Cases compare Python, TypeScript, Lua and C callers against upstream Requests and CPython."),
    "numpy": ("NumPy", "NumPy & linalg (C99)", "Pinned NumPy 2.2.4 core ndarray and numpy.linalg public exports implemented in portable C99 (numpy.c, numpy_linalg.c). Cases compare Python, TypeScript, Lua and C callers against upstream NumPy."),
    "itertools": ("itertools", "itertools & functools (C99)", "Pinned CPython 3.13 itertools and functools public exports implemented in portable C99 (itertools.c, functools.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "argparse": ("argparse", "argparse (C99)", "Pinned CPython 3.13 argparse CLI parser, subparsers and Namespace APIs implemented in portable C99 (argparse.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "tkinter": ("Tkinter", "Tkinter &amp; ttk", "The inventory counts public exports of tkinter, tkinter.ttk and tkinter.messagebox in CPython 3.13.5 and public members of 14 selected classes. Inherited methods run on each listed class. The ZX interpreter and a native Linux executable run the same Python program against Tcl/Tk 8.6. Each result is compared with CPython on a private display. Dialog cases invoke real Tk buttons. Other languages run ten separate C99 probes. The score covers the listed inputs and excludes other submodules, platforms and untested option combinations."),
}

PY_LIB_SUITES = {
    "re", "pathlib", "collections", "datetime", "struct",
    "random", "requests", "numpy", "itertools", "argparse", "tkinter",
}

for name in PY_LIB_SUITES - {"tkinter"}:
    label, scope, _ = SUITES[name]
    SUITES[name] = (label, scope,
        "The pinned inventory counts public exports of the listed reference modules and public members of the classes selected in refresh.py. Untested names remain in the denominator. Python, TypeScript, JavaScript, Lua and C call the shared C99 modules; Java calls the C99 comparison program through a named binding. Each case compares its normalized output with the reference Python implementation. Only Python also measures a native executable here. Numeric comparisons use the case tolerance, defaulting to 1e-6. A passing row describes its listed inputs, not every method, overload, submodule or binary interface.")

PY_LIB_EXAMPLES = {
    "re": (
        "import re\nprint(re.findall(r'\\d+', 'port 8080 and 443'))",
        "import * as re from './modules/python-re/re';\nre.findall('\\\\d+', 'port 8080 and 443');",
        "import * as re from './modules/python-re/re.c';\nre.findall('\\\\d+', 'port 8080 and 443');",
        "local re = require('./modules/python-re/re.c')\nprint(re.findall('\\\\d+', 'port 8080 and 443')[1])",
        'Value fn = zx_import("./modules/python-re/re.c", "findall");\nValue out = zx_call(fn, "\\\\d+", "port 8080 and 443");',
    ),
    "pathlib": (
        "from pathlib import Path\np = Path('/var/log') / 'ziran' / 'server.log'\nprint(p.stem, p.suffix)",
        "import * as pathlib from './modules/python-pathlib/pathlib';\nconst p = pathlib.Path('/var/log').joinpath('ziran', 'server.log');",
        "import * as pathlib from './modules/python-pathlib/pathlib.c';\nconst p = pathlib.Path('/var/log').joinpath('ziran', 'server.log');",
        "local pathlib = require('./modules/python-pathlib/pathlib.c')\nlocal p = pathlib.Path('/var/log').joinpath('ziran', 'server.log')",
        'Value Path = zx_import("./modules/python-pathlib/pathlib.c", "Path");\nValue p = zx_method(zx_call(Path, "/var/log"), "joinpath", "ziran", "server.log");',
    ),
    "collections": (
        "from collections import Counter, deque\nq = deque([1, 2, 3], maxlen=3)\nCounter('ziran').most_common(2)",
        "import * as col from './modules/python-collections/collections';\nconst c = col.Counter('ziran'); c.most_common(2);",
        "import * as col from './modules/python-collections/collections.c';\nconst c = col.Counter('ziran'); c.most_common(2);",
        "local col = require('./modules/python-collections/collections.c')\nlocal c = col.Counter('ziran'); print(c.total())",
        'Value Counter = zx_import("./modules/python-collections/collections.c", "Counter");\nValue top = zx_method(zx_call(Counter, "ziran"), "most_common", 2);',
    ),
    "datetime": (
        "import datetime\ndt = datetime.datetime(2026, 12, 14, 12, 0) + datetime.timedelta(hours=3)",
        "import * as dt from './modules/python-datetime/datetime';\ndt.datetime(2026, 12, 14, 12, 0, 0).isoformat();",
        "import * as dt from './modules/python-datetime/datetime.c';\ndt.datetime(2026, 12, 14, 12, 0, 0).isoformat();",
        "local dt = require('./modules/python-datetime/datetime.c')\nprint(dt.datetime(2026, 12, 14, 12, 0, 0).isoformat())",
        'Value dt_ctor = zx_import("./modules/python-datetime/datetime.c", "datetime");\nValue s = zx_method(zx_call(dt_ctor, 2026, 12, 14, 12, 0, 0), "isoformat");',
    ),
    "struct": (
        "import struct, base64\nblob = struct.pack('>HI', 7, 1024)\nstruct.unpack('>HI', base64.b64decode(base64.b64encode(blob)))",
        "import * as st from './modules/python-struct/struct';\nimport * as b64 from './modules/python-binascii/base64';\nst.unpack('>HI', b64.b64decode(b64.b64encode(st.pack('>HI', 7, 1024))));",
        "import * as st from './modules/python-struct/struct.c';\nimport * as b64 from './modules/python-binascii/base64.c';\nst.unpack('>HI', b64.b64decode(b64.b64encode(st.pack('>HI', 7, 1024))));",
        "local st = require('./modules/python-struct/struct.c')\nlocal u = st.unpack('>HI', st.pack('>HI', 7, 1024))",
        'Value pack = zx_import("./modules/python-struct/struct.c", "pack");\nValue blob = zx_call(pack, ">HI", 7, 1024);',
    ),
    "random": (
        "import random, statistics\nrandom.seed(42)\n[statistics.mean([2, 4, 6, 8]), random.randint(1, 100)]",
        "import * as rnd from './modules/python-random/random';\nimport * as stat from './modules/python-statistics/statistics';\nrnd.seed(42); stat.mean([2, 4, 6, 8]);",
        "import * as rnd from './modules/python-random/random.c';\nimport * as stat from './modules/python-statistics/statistics.c';\nrnd.seed(42); stat.mean([2, 4, 6, 8]);",
        "local rnd = require('./modules/python-random/random.c')\nlocal stat = require('./modules/python-statistics/statistics.c')\nrnd.seed(42); print(stat.mean(table.array(2, 4, 6, 8)), rnd.randint(1, 100))",
        'Value mean = zx_import("./modules/python-statistics/statistics.c", "mean");\nValue m = zx_call(mean, zx_list(2, 4, 6, 8));',
    ),
    "requests": (
        "import requests\nreq = requests.Request('GET', 'https://ziran-lang.org/api', params={'q': 'c99'}).prepare()",
        "import * as req from './modules/requests/requests';\nreq.Request('GET', 'https://ziran-lang.org/api', {}, null, { q: 'c99' }).prepare();",
        "import * as req from './modules/requests/requests.c';\nreq.Request('GET', 'https://ziran-lang.org/api', {}, null, { q: 'c99' }).prepare();",
        "local req = require('./modules/requests/requests.c')\nlocal p = req.Request('GET', 'https://ziran-lang.org/api', table.torecord({}), nil, table.torecord({ q = 'c99' })).prepare()",
        'Value Req = zx_import("./modules/requests/requests.c", "Request");\nValue prep = zx_method(zx_call(Req, "GET", "https://ziran-lang.org/api"), "prepare");',
    ),
    "numpy": (
        "import numpy as np\na = np.array([[1.0, 2.0], [3.0, 4.0]])\nnp.linalg.det(a)",
        "import * as np from './modules/numpy/numpy';\nconst a = np.array([[1, 2], [3, 4]]); np.linalg.det(a);",
        "import * as np from './modules/numpy/numpy.c';\nconst a = np.array([[1, 2], [3, 4]]); np.linalg.det(a);",
        "local np = require('./modules/numpy/numpy.c')\nlocal a = np.array(table.array(table.array(1, 2), table.array(3, 4)))\nprint(np.linalg.det(a))",
        'Value arr = zx_import("./modules/numpy/numpy.c", "array");\nValue det = zx_import("./modules/numpy/numpy_linalg.c", "det");\nValue v = zx_call(det, zx_call(arr, zx_list(zx_list(1.0, 2.0), zx_list(3.0, 4.0))));',
    ),
    "itertools": (
        "import itertools, functools\nlist(itertools.combinations([1, 2, 3], 2))\nfunctools.reduce(lambda x, y: x + y, [1, 2, 3, 4])",
        "import * as it from './modules/python-itertools/itertools';\nimport * as fn from './modules/python-itertools/functools';\nit.combinations([1, 2, 3], 2); fn.reduce((a: number, b: number) => a + b, [1, 2, 3, 4]);",
        "import * as it from './modules/python-itertools/itertools.c';\nimport * as fn from './modules/python-itertools/functools.c';\nit.combinations([1, 2, 3], 2); fn.reduce((a, b) => a + b, [1, 2, 3, 4]);",
        "local it = require('./modules/python-itertools/itertools.c')\nlocal fn = require('./modules/python-itertools/functools.c')\nfn.reduce(function(a, b) return a + b end, table.array(1, 2, 3, 4))",
        'Value comb = zx_import("./modules/python-itertools/itertools.c", "combinations");\nValue pairs = zx_call(comb, zx_list(1, 2, 3), 2);',
    ),
    "argparse": (
        "import argparse\np = argparse.ArgumentParser(prog='demo')\np.add_argument('target')\np.parse_args(['build'])",
        "import * as ap from './modules/python-argparse/argparse';\nconst p = ap.ArgumentParser({ prog: 'demo' }); p.add_argument('target'); p.parse_args(['build']);",
        "import * as ap from './modules/python-argparse/argparse.c';\nconst p = ap.ArgumentParser({ prog: 'demo' }); p.add_argument('target'); p.parse_args(['build']);",
        "local ap = require('./modules/python-argparse/argparse.c')\nlocal p = ap.ArgumentParser(table.torecord({ prog = 'demo' })); p.add_argument('target')",
        'Value AP = zx_import("./modules/python-argparse/argparse.c", "ArgumentParser");\nValue p = zx_call(AP, zx_props("prog", "demo")); zx_method(p, "add_argument", "target");',
    ),
    "tkinter": (
        "import tkinter as tk\nfrom tkinter import ttk\nroot = tk.Tk(); root.title('Ziran Tk'); ttk.Button(root, text='Build').pack()",
        "import * as tk from './modules/tkinter/tkinter';\nimport * as ttk from './modules/tkinter/tkinter_ttk';\nconst root = tk.Tk(); root.title('Ziran Tk'); ttk.Button(root, { text: 'Build' }).pack();",
        "import * as tk from './modules/tkinter/tkinter.c';\nimport * as ttk from './modules/tkinter/tkinter_ttk.c';\nconst root = tk.Tk(); root.title('Ziran Tk'); ttk.Button(root, { text: 'Build' }).pack();",
        "local tk = require('./modules/tkinter/tkinter.c')\nlocal ttk = require('./modules/tkinter/tkinter_ttk.c')\nlocal root = tk.Tk(); root.title('Ziran Tk'); ttk.Button(root, table.torecord({ text = 'Build' })).pack()",
        'Value Tk = zx_import("./modules/tkinter/tkinter.c", "Tk");\nValue root = zx_call(Tk); zx_method(root, "title", "Ziran Tk");',
    ),
}


GROUPS = {
    'languages': ('Languages', ('c', 'java', 'typescript', 'javascript', 'lua', 'python')),
    'frameworks': ('Frameworks', ('react', 'react-native', 'react-dom', 'mui', 'love', 'libgdx')),
    'ui': ('UI, graphics & documents', ('three', 'raylib', 'raygui', 'direct2d', 'cui', 'marked', 'xterm', 'tkinter')),
    'core': ('Python libraries', ('re', 'pathlib', 'collections', 'datetime', 'struct', 'itertools', 'argparse')),
    'science': ('Math, science & network', ('numpy', 'random', 'requests')),
    'web': ('Standards & data formats', ('html', 'css', 'json', 'xml')),
    'platforms': ('Platform APIs', ('android', 'android-ndk', 'linux', 'windows')),
}
REPORTS = {name: SUITES[name][0] for _, names in GROUPS.values()
           for name in names if name in SUITES}
if REPORTS.keys() != SUITES.keys():
    raise ValueError('Each coverage suite needs a group')
REPORTS.update(android='Android', linux='Linux', behavior='Behavior checks', conformance='Conformance', method='Measurement details')


def write_page(name, title, description, content, snapshot=None):
    path = '/coverage' + (f'/{name}' if name else '')
    if name:
        navigation = ['<a href="/coverage">Overview</a>']
        for slug, label in REPORTS.items():
            current = ' aria-current="page"' if slug == name else ''
            navigation.append(f'<a href="/coverage/{slug}"{current}>{label}</a>')
    else:
        navigation = [f'<a href="#{key}">{label}</a>' for key, (label, _) in GROUPS.items()]
        navigation.append('<a href="/core">Core modules →</a>')
    data = ''
    if snapshot:
        # Fixture strings must never close the JSON script tag.
        serialized = json.dumps(snapshot, indent=2, ensure_ascii=False).replace('<', '\\u003c')
        data = f'<script type="application/json" id="snapshot-data">\n{serialized}\n</script>'
    template = Template(Path(__file__).with_name('coverage.html').read_text())
    html = template.substitute(
        path=path, title=escape(title), description=escape(description),
        header=site_header(path), assets='../assets' if name else 'assets',
        navigation='\n'.join(navigation), content=content, snapshot=data,
        heading='' if name else '<header class="coverage-intro"><h1>Compatibility coverage</h1>'
        '<p>Percentages show the share of entries that passed in each test inventory.</p></header>',
        navigation_label='Coverage reports' if name else 'Coverage categories')
    page = SITE / (path[1:] + '.html')
    page.parent.mkdir(exist_ok=True)
    page.write_text(html)


def read_snapshot(name):
    page = SITE / 'coverage' / f'{name}.html'
    data = page.read_text().split('<script type="application/json" id="snapshot-data">', 1)[1]
    return json.loads(data.split('</script>', 1)[0])


def write_suite(name, suite, measured):
    label = SUITES[name][0]
    write_page(name, f'{label} coverage',
               f'Ziran {label} test results, searchable inventory, case evidence and pinned sources.',
               section(name, suite, measured),
               {name: suite, 'measurements': {name: measured},
                'groups': evidence_ui.groups(name, suite, measured)})


def render(refresh_all=True, *, seed_history=False):
    evidence_ui.profiles.cache_clear()
    evidence_ui.samples.cache_clear()
    profiles = evidence_ui.profiles()
    for reports, mapping in ((profiles, evidence_ui.RELATED), (evidence_ui.samples(), evidence_ui.SAMPLES)):
        assigned = {key for keys in mapping.values() for key in keys}
        if assigned != reports.keys() or not mapping.keys() <= SUITES.keys() | {'sdk'}:
            raise ValueError(f'Check coverage card assignments for {assigned ^ reports.keys()}')
    cards = {}
    for name in SUITES:
        if not (SITE / 'coverage' / f'{name}.html').is_file():
            continue
        data = read_snapshot(name)
        suite, measured = data[name], data['measurements'][name]
        if seed_history and 'comparison' not in measured:
            evidence_ui.previous_run(name, suite, measured, git)
        cards[name] = card(name, suite, heading=3)
        if refresh_all:
            write_suite(name, suite, measured)
    for key, label, report in site_compatibility.export_reports():
        cards[key] = export_card(key, label, report, heading=3)
    for key, label, total, scope, reference in site_compatibility.platform_inventories():
        platform_card = partial(scorecard, reference=card_reference(label, *reference))
        if key == 'android':
            report = site_android.read_report()
            counts = (report['verified'], report['failed'], report['untested'])
            cards[key] = platform_card(key, label, counts, scope=scope, url='/coverage/android', heading=3,
                                        link=lambda state, text: f'<a href="/coverage/android?state={state}#android-features">{text}</a>')
            write_page(key, 'Android API coverage', 'Measured Android SDK constant access through Java and ZX.',
                       site_android.content(report, platform_card, explorer),
                       {'android_report': '/assets/android-coverage.json?v=' + hashlib.sha256(site_android.REPORT.read_bytes()).hexdigest()[:12]})
        elif key == 'linux':
            report = site_linux.read_report()
            counts = (report['verified'], report['failed'], report['untested'])
            cards[key] = platform_card(key, label, counts, scope=scope, url='/coverage/linux', heading=3,
                                        link=lambda state, text: f'<a href="/coverage/linux?state={state}#linux-features">{text}</a>')
            suite = site_linux.suite(report)
            write_page(key, 'Linux API coverage', 'Measured Linux syscall behavior through C99 and ZX.',
                       site_linux.content(report, platform_card, explorer),
                       {'linux': suite, 'measurements': {'linux': {}}, 'groups': evidence_ui.groups('linux', suite, {})})
        else:
            cards[key] = platform_card(key, label, (0, 0, total), scope=scope, heading=3)

    order = [key for _, names in GROUPS.values() for key in names]
    if set(order) != cards.keys() or len(order) != len(cards):
        raise ValueError('Each compatibility card needs one category')
    groups = []
    for key, (label, names) in GROUPS.items():
        groups.append(f'<h2 class="coverage-category" id="{key}">{label}'
                      f'<span aria-label="{len(names)} compatibility targets">{len(names)}</span></h2>'
                      + ''.join(cards[name] for name in names))
    grid = ''.join(groups)
    write_page('', 'Compatibility coverage',
               'Language, framework, library, web standard and platform API compatibility on shared C99 modules.',
               f"""<div class="standards-grid">{grid}</div>
               <nav class="report-links" aria-label="Detailed results">
                 <a id="behavior" href="/coverage/behavior">Behavior</a>
                 <a href="/coverage/conformance">Conformance</a>
                 <a href="/coverage/method">Method</a>
               </nav>""")
    if refresh_all:
        site_behavior.render(profiles, write_page)
        write_page('method', 'Measurement details',
                   'How to read and reproduce Ziran coverage measurements and verify source hashes.',
                   Path(__file__).with_name('coverage_method.html').read_text())
        sitemap = SITE / 'sitemap.xml'
        text = re.sub(r'  <url><loc>https://ziran-lang.org/coverage/[^<]+</loc></url>\n', '', sitemap.read_text())
        marker = '  <url><loc>https://ziran-lang.org/coverage</loc></url>\n'
        entries = ''.join(f'  <url><loc>https://ziran-lang.org/coverage/{name}</loc></url>\n' for name in REPORTS)
        text = text.replace(marker, marker + entries)
        text = re.sub(r'  <url><loc>https://ziran-lang.org/examples/[^<]+</loc></url>\n', '', text)
        marker = '  <url><loc>https://ziran-lang.org/examples</loc></url>\n'
        entries = ''.join(f'  <url><loc>https://ziran-lang.org/examples/{name}</loc></url>\n' for name in DEMOS)
        sitemap.write_text(text.replace(marker, marker + entries))


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode().strip()


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def javascript_inputs():
    # Query the compiler's existing dependency target and preprocess the exact
    # headless runner source list with its production flags. DOM/CSS parsers
    # linked into ziran-run remain inputs; display/layout providers do not.
    runner_rule = ("coverage-javascript-inputs:\n"
                   "\t@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) "
                   "$(shell pkg-config --cflags libxml-2.0) -MM -MT coverage-javascript "
                   "$(ZX_RUN_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS) $(ZX_POSIX_HOST)\n"
                   "\t@$(CC) $(COMPILER_FLAGS) -MM -MT coverage-javascript-native "
                   "$(ZX_CORE) src/zx/execute.c $(ZX_POSIX_HOST)\n")
    paths = set()
    for args in (["make", "-s", "ziran-compiler-inputs"],
                 ["make", "-s", "--eval=" + runner_rule, "coverage-javascript-inputs"]):
        text = subprocess.check_output(args, cwd=ROOT, text=True)
        for rule in text.replace("\\\n", " ").splitlines():
            paths.update(shlex.split(rule.split(":", 1)[1]))
    # Generated native programs include this header even though the compiler
    # itself only emits its name, so discover its transitive inputs separately.
    emitted = subprocess.check_output(
        [os.environ.get("CC", "cc"), "-std=gnu11", "-DZIRAN_NATIVE", "-Isrc", "-MM", "-MT", "coverage-native-header", "-x", "c", "-"],
        input='#include "zx/native_ops.h"\n', cwd=ROOT, text=True)
    for rule in emitted.replace("\\\n", " ").splitlines():
        paths.update(shlex.split(rule.split(":", 1)[1]))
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
    return paths


def python_library_sources():
    # Follow the compiler import table and quoted C99 dependencies. New shared
    # kernels must be part of the frozen source evidence for their consumers.
    table = (ROOT / "src/compiler/python/parser.c").read_text()
    paths = re.findall(r'\{"[\w.]+", "([\w-]+/\w+\.c)"\}', table)
    if not paths:
        raise ValueError("No Python library entries found in the compiler import table")
    modules = ROOT / "modules"
    pending = [modules / path for path in paths]
    pending.extend((modules / "python").glob("*.c"))
    seen = set()
    while pending:
        source = pending.pop().resolve()
        if source in seen:
            continue
        seen.add(source)
        yield str(source.relative_to(ROOT))
        for dep in re.findall(r'(?:#include\s+|zxv?_import\(\s*)"([\w./-]+\.[ch])"',
                              source.read_text()):
            pending.append(source.parent / dep)


def capture(name):
    paths = {"Makefile", "package.json", "package-lock.json", "ziran",
             "tests/coverage/run.ts", "tests/coverage/compiler.ts",
             "tests/coverage/inventory.schema.json", "tests/coverage/README.md",
             "scripts/site_coverage.py"}
    directories = [f"tests/coverage/{name}"]
    if name in {"json", "xml"}:
        directories += ["tests/coverage/standards", "tests/coverage/json"]
    if name in {"json", "xml"}:
        directories.append("modules/host")
        paths.update({"tests/coverage/freeze.ts", "tests/coverage/native.ts",
                      "tests/coverage/portable.ts", "tools/web/reader.c",
                      "tools/native-env", "tools/compiler-cache.py"})
    if name == "json":
        paths.add("modules/text/rope.h")
        directories += ["modules/math", "modules/json", "tools/runner",
                        "tools/web", "src/platform/web"]
    if name in {"direct2d", "raylib", "raygui"}:
        paths.add("tests/coverage/graphics.ts")
    if name in {"raylib", "raygui"}:
        directories.append("modules/raylib")
        paths.update({"modules/raster/encode.h", "modules/raster/gif.h", "modules/raster/truetype.h"})
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        directories += ["tools/runner", "tools/web"]
        paths.add("tools/native-env")
        # The frozen browser worker uses the installed Playwright driver to
        # control a private Chromium process, including real user activation.
        paths.update(str(p.relative_to(ROOT)) for p in
                     (ROOT / "node_modules/playwright-core/lib").rglob("*") if p.is_file())
        paths.add("node_modules/playwright-core/package.json")
        paths.add("node_modules/playwright-core/index.js")
    if name == "raylib":
        directories += ["modules/audio", "modules/files"]
    if name == "raygui":
        paths.update({"tests/coverage/raylib/run.ts", "tests/coverage/raylib/reference.py",
                      "tests/coverage/raylib/browser.ts"})
    if name == "direct2d":
        directories.append("modules/direct2d")
    if name == "python":
        paths.update({"modules/csv/csv.c", "tools/runner/sources.py", "tools/native-env"})
        paths.update({"modules/text/unicode.h", "modules/text/zx-package.json"})
        paths.update({"modules/bytes/utf8.h", "modules/crypto/sha512.h"})
        paths.update("modules/http/" + source for source in (
            "service.json", "protocol.c", "protocol.h", "request.h", "validation.h", "curl.c"))
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        paths.update(python_library_sources())
    if name == "javascript":
        directories.append("tests/coverage/conformance")
    if name == "typescript":
        paths.update(["tests/coverage/conformance/adapter.ts", "tests/coverage/conformance/sources.json"])
    if name in {"java", "python", "raylib", "raygui", "direct2d", "typescript", "javascript"}:
        paths.add("tests/coverage/freeze.ts")
    if name in {"c", "java", "python", "raylib", "raygui", "direct2d", "typescript", "javascript"}:
        paths.add("tools/web/reader.c")
    if name in {"c", "java", "python", "raylib", "raygui", "direct2d", "typescript"}:
        paths.add("tests/coverage/portable.ts")
    if name in {"c", "java", "python", "raylib", "raygui", "direct2d", "typescript", "javascript", "three"}:
        paths.add("tests/coverage/native.ts")
    if name in {"c", "java", "python", "raylib", "raygui", "direct2d", "typescript", "javascript", "html"}:
        paths.add("tools/compiler-cache.py")
        paths.update(f"modules/host/{file}" for file in ("services.c", "services.h", "c_service.c", "c_service.h"))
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
    elif name == "three":
        directories.append("src/platform/posix")
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/ui/html", "modules/three", "modules/host"]
        paths.update(["modules/ui/components.h", "tools/compiler-cache.py",
                      "node_modules/three/build/three.module.js", "node_modules/three/build/three.core.js"])
    elif name in {"react", "mui", "cui"}:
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
        if name == "mui":
            directories.append("modules/mui")
    elif name in {"java", "python", "raylib", "raygui", "direct2d"}:
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/zx2c", "src/ui/html", "src/platform/posix",
                        "src/platform/web", "modules/host"]
    elif name in PY_LIB_SUITES:
        paths.update({"modules/bytes/utf8.h", "modules/crypto/sha512.h"})
        paths.update({"modules/text/unicode.h", "modules/text/zx-package.json"})
        paths.update(python_library_sources())
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        paths.update(["tests/coverage/native.ts", "tests/coverage/freeze.ts",
                      "tests/coverage/portable.ts", "tools/native-env"])
        directories += ["tests/coverage/pylibs", "src/compiler", "src/zx", "src/zx2c",
                        "src/ui/html", "src/platform/posix", "modules/host"]
        if name == "requests":
            directories += ["tools/runner", "modules/http"]
    elif name == "libgdx":
        paths.update({"examples/gdx/Catch.java", "tools/compiler-cache.py"})
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/zx2c", "src/ui/html", "src/platform/posix",
                        "modules/math", "modules/ui", "modules/gdx", "modules/host"]
    elif name == "love":
        # This standalone runner links the non-UI ZX runtime and LÖVE's own
        # graphics providers; CSS/layout and the C99 frontend are not its inputs.
        paths.difference_update({"tests/coverage/run.ts", "tests/coverage/README.md"})
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/zx", "src/compiler", "src/platform/web", "tools/web",
                        "modules/love", "modules/math", "modules/audio",
                        "modules/files", "modules/host", "modules/raster",
                        "modules/bytes", "modules/zip", "modules/crypto", "src/ui/html"]
    elif name == "javascript":
        paths.update(javascript_inputs())
    elif name == "lua":
        # Pure Lua links the compiler and non-UI runtime, not native UI layout.
        # Keep the HTML parser because it is part of the compiler executable,
        # and the host module because the production ZX runner links it.
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/platform/posix",
                        "src/platform/web", "src/ui/html", "tools/web",
                        "modules/host"]
    else:
        directories += ["src"]
    for directory in directories:
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / directory).rglob("*") if p.is_file() and not any(part in {".git", "build", "node_modules", "__pycache__"} for part in p.relative_to(ROOT).parts))
    if name in {"love", "lua"}:
        paths = {p for p in paths if not p.startswith("src/zx/ui/")}
    modified = set(git("diff", "HEAD", "--name-only").splitlines())
    tracked = set(git("ls-files").splitlines())
    inputs = []
    modules = {}
    for p in sorted(paths):
        item = {"path": p, "sha256": digest(ROOT / p),
                "modified": p in modified or p not in tracked, "tracked": p in tracked}
        parts = Path(p).parts
        if len(parts) > 2 and parts[0] == "modules":
            module = ROOT / parts[0] / parts[1]
            relative = str(Path(*parts[2:]))
            if module not in modules:
                def module_git(*args):
                    return subprocess.check_output(["git", "-C", str(module), *args]).decode().strip()
                modules[module] = {
                    "changes": set(module_git("diff", "HEAD", "--name-only").splitlines()),
                    "tracked": set(module_git("ls-files").splitlines()),
                    "origin": module_git("remote", "get-url", "origin").removesuffix(".git"),
                    "commit": module_git("rev-parse", "HEAD"),
                }
            metadata = modules[module]
            module_tracked = relative in metadata["tracked"]
            item.update(modified=relative in metadata["changes"] or not module_tracked, tracked=module_tracked)
            if not item["modified"]:
                origin = metadata["origin"]
                if not origin.startswith("https://git.waozi.xyz/"):
                    raise ValueError(f"Unexpected module origin: {origin}")
                item["source_url"] = f'{origin}/src/commit/{metadata["commit"]}/{relative}'
        inputs.append(item)
    return {"suite": name, "commit": git("rev-parse", "HEAD"), "inputs": inputs}


def inventory_reference(name, suite):
    source = suite["sources"][0]
    url = source.get("definitions", source["url"])
    if name == "javascript":
        url = url.replace("/blob/", "/tree/")
    if name == "typescript":
        url += "/internal/bundled/libs"
    version = ("Webref " if name == "css" else "") + suite["inventory_version"]
    return version, url


def reference_link(name, suite):
    if name == "cui":
        return f'<a class="baseline" href="{CUI_REFERENCE}" aria-label="CUI reference">CUI reference ↗</a>'
    version, url = inventory_reference(name, suite)
    label = SUITES[name][0]
    display = version[:12] if re.fullmatch(r"[a-f0-9]{40}", version) else version
    return (f'<a class="baseline" title="{escape(version)}" href="{escape(url)}" '
            f'aria-label="{label} reference, {escape(version)}">'
            f'Reference · {escape(display)}</a>')


def javascript_assertions(suite):
    # Keep self-checks separate from differential credit. A completed run has
    # the same assertion count on each of the three execution paths. Only a
    # reference engine can confirm that a file completes without assertions.
    if suite["name"] != "javascript" or not any("assertions" in row for row in suite["results"]):
        return ""
    passed = checks = zero = unresolved = 0
    for result in suite["results"]:
        counts = result.get("assertions", {})
        count = counts.get("zx")
        if (isinstance(count, int) and count == counts.get("portable")
                and count == counts.get("native")
                and (result["status"] == "pass" or count > 0 and result["status"] != "fail")):
            passed += 1
            checks += count
            zero += count == 0
            unresolved += result["status"] == "unresolved"
    total = len(suite["results"])
    text = f'{passed:,} / {total:,} files completed on all three Ziran backends ({100 * passed / total:.2f}%)'
    notes = [f'ZX, native and portable web each completed {checks:,} SameValue assertions across {passed - zero:,} files.']
    if zero:
        notes.append(f'In {zero:,} additional {"file" if zero == 1 else "files"}, the reference and all three backends finished without reaching an assertion.')
    if unresolved:
        notes.append(f'The comparison below gives no passing credit for the {unresolved:,} {"file" if unresolved == 1 else "files"} without a usable reference.')
    return f'<p><strong>Test262 execution · {text}.</strong> {" ".join(notes)}</p>'


def coverage_ring(name, label, counts):
    passed, failed, untested = counts
    total = sum(counts)
    percent = f"{round(100 * passed / total, 1):g}"
    if percent == "100" and passed < total:
        percent = "&gt;99.9"
    elif percent == "0" and passed:
        percent = "&lt;0.1"
    circumference = 2 * math.pi * 44
    arc = circumference * passed / total
    fail_arc = circumference * failed / total
    return f'''<svg class="coverage-ring" viewBox="0 0 120 120" role="img" aria-labelledby="{name}-diagram-title">
        <title id="{name}-diagram-title">{label} · {passed:,} passed, {failed:,} failing, {untested:,} untested</title>
        <circle class="ring-track" cx="60" cy="60" r="44" />
        <circle class="ring-pass" cx="60" cy="60" r="44" stroke-dasharray="{arc:.5f} {circumference:.5f}" transform="rotate(-90 60 60)" />
        <circle class="ring-fail" cx="60" cy="60" r="44" stroke-dasharray="{fail_arc:.5f} {circumference:.5f}" stroke-dashoffset="{-arc:.5f}" transform="rotate(-90 60 60)" />
        <text class="ring-value" x="60" y="58" text-anchor="middle">{percent}%</text>
        <text class="ring-label" x="60" y="73" text-anchor="middle">passed</text>
      </svg>'''


# The first inventory source can be a test suite, package download or build
# artifact. Keep those pins in the evidence and link readers to the public API.
API_DOCS = {
    'react': 'https://react.dev/reference/react',
    'react-native': 'https://reactnative.dev/docs/components-and-apis',
    'react-dom': 'https://react.dev/reference/react-dom',
    'react-dom/client': 'https://react.dev/reference/react-dom/client',
    'mui': 'https://mui.com/material-ui/all-components/',
    'love': 'https://love2d.org/wiki/love',
    'libgdx': 'https://javadoc.io/doc/com.badlogicgames.gdx/gdx/{version}/index.html',
    'three': 'https://threejs.org/docs/',
    'raylib': 'https://www.raylib.com/cheatsheet/cheatsheet.html',
    'direct2d': 'https://learn.microsoft.com/en-us/windows/win32/direct2d/reference',
    'cui': CUI_REFERENCE,
    'marked': 'https://marked.js.org/using_advanced',
    'xterm': 'https://xtermjs.org/docs/api/terminal/classes/terminal/',
}


def card_reference(label, version, url, *, display=None):
    title = escape(f'{label} reference, {version}')
    return (f'<a class="card-reference" href="{escape(url)}" title="{title}" aria-label="{title}">'
            f'{escape(display or version)}<span aria-hidden="true">↗</span></a>')


def reference_source_url(source):
    # The public manual for the POSIX implementation is filed under os.path.
    return source['url'].replace('/posixpath.html', '/os.path.html')


def python_references(name, suite):
    # Each inventory records the main API manual on its public entries. The
    # additional modules have their own chapters, even within a shared score.
    primary = next(item['url'] for item in suite['features'] if item['category'] == name)
    docs = {name: primary}
    for source in suite['sources'][1:]:
        module = source['name'].split()[0]
        if module == 'numpy.linalg':
            docs[module] = urljoin(primary, 'routines.linalg.html')
        else:
            docs[module] = reference_source_url(source)
    return docs


def suite_reference(name, suite):
    label = SUITES[name][0]
    version = suite['inventory_version']
    if name in PY_LIB_SUITES:
        url = python_references(name, suite)[name]
        if version.startswith('CPython '):
            version = version.removeprefix('CPython ')
            display = f'{label} API'
        else:
            display = f'API · {version}'
    elif name in API_DOCS:
        url = API_DOCS[name].format(version=version)
        display = 'API · ' + version.split(' / ')[0]
        if name in {'direct2d', 'cui'}:
            display = 'API reference'
    elif name == 'python':
        series = '.'.join(version.split()[-1].split('.')[:2])
        url = f'https://docs.python.org/{series}/reference/'
        display = f'Python {series}'
    elif name == 'javascript':
        url, display = 'https://tc39.es/ecma262/', 'ECMA-262'
        version = f'Test262 {version[:12]}'
    elif name == 'css':
        url, display = 'https://www.w3.org/TR/css/', 'W3C CSS'
        version = f'Webref {version}'
    else:
        # These inventories are taken directly from the specification or
        # manual. raygui publishes its public declarations in the header.
        version, url = inventory_reference(name, suite)
        display = version
        if name == 'c':
            display = 'WG14 ' + version.split(' / ')[-1]
        elif name == 'html':
            display = 'WHATWG ' + version.split(' / ')[-1][:8]
        elif name == 'xml':
            display = version.split(' (')[0]
        elif name == 'raygui':
            url = suite['features'][0]['url']
            display = f'API · {version}'
        return card_reference(label, version, url, display=display)
    return card_reference(label, 'inventory ' + version, url, display=display)


def scorecard(name, label, counts, *, reference, url=None, scope='', link=None, popover='', heading=2):
    anchor = ' id="exports"' if name == 'react-native' and popover else ''
    title = escape(label)
    actions = f'<small>{escape(scope)}</small>' if scope else ''
    if url:
        primary = 'card-details' if name in FRAMEWORKS else 'card-link'
        actions += f'<a class="{primary}" href="{url}" aria-label="{title} details">Details</a>'
        if name in FRAMEWORKS:
            example = FRAMEWORKS[name][1]
            actions += f'<a class="card-link" href="{example}" aria-label="{title} live example">Live example</a>'
    elif popover:
        actions += (f'<button id="{name}" class="card-link" popovertarget="{name}-names" '
                    f'aria-label="{title} export details">Details</button>')
    if actions:
        actions = f'<div class="card-actions">{actions}</div>'
    key = []
    for state, title_text, value in zip(('pass', 'fail', 'untested'), ('Passed', 'Failing', 'Untested'), counts):
        number = f'{value:,}'
        if link and value:
            number = link(state, number)
        key.append(f'<li><i class="swatch {state}" aria-hidden="true"></i>{title_text}<strong>{number}</strong></li>')
    return f'''<article id="{name}-card" class="standard-card" aria-labelledby="{name}-card-title">
      <div class="card-heading"{anchor}><h{heading} id="{name}-card-title">{title}</h{heading}>{reference}</div>
      {coverage_ring(name, label, counts)}
      <ul class="chart-key" aria-label="{label}">{''.join(key)}</ul>
      {actions}{popover}</article>'''


def profile_card(name, label, profile, url, scope='', *, heading=2):
    data = evidence_ui.profiles()[profile]
    counts = Counter(row['status'] for row in data['results'])
    pin = data['reference']
    handbook = 'https://www.typescriptlang.org/docs/handbook/intro.html'
    return scorecard(name, label, (counts['pass'], counts['fail'], counts['unresolved']),
                     reference=card_reference(SUITES[name][0], pin['version'], handbook, display='Handbook'),
                     url=url, scope=scope, heading=heading,
                     link=lambda state, text: site_behavior.link(profile, text, 'unresolved' if state == 'untested' else state))


def export_card(name, label, report, *, heading=2):
    lists = []
    for field, label_text in [('exposed', 'Passed'), ('absent', 'Failing')]:
        names = report[field]
        if names:
            items = ''.join(f'<li><code>{escape(symbol)}</code></li>' for symbol in names)
            lists.append(f'<h3>{label_text} · {len(names)}</h3><ul>{items}</ul>')
    links, pins = [], []
    for entry in report['entries']:
        package, version = entry['name'], entry['version']
        subpath = package.removeprefix(name).lstrip('/')
        links.append(card_reference(package, version, API_DOCS[package], display=subpath))
        source = f"https://cdn.jsdelivr.net/npm/{name}@{version}/{entry['file']}"
        pins.append(f'<a href="{escape(source)}">{escape(package)}</a>')
    popup = f'''<div popover id="{name}-names" class="export-names" aria-label="{label} exports">
      <button popovertarget="{name}-names" popovertargetaction="hide" aria-label="Close">×</button>
      <h2>{label} · {escape(report['version'])}</h2>
      <p>Inventory sources · {" · ".join(pins)}</p>{''.join(lists)}</div>'''
    return scorecard(name, label, (len(report['exposed']), report['missing'], 0),
                     reference=''.join(links), scope='Exports', popover=popup, heading=heading)


def card(name, suite, *, detail=False, heading=2):
    label = SUITES[name][0]
    if name == 'typescript':
        if detail:
            return profile_card(name, 'Diagnostics', 'diagnostics', None)
        return profile_card(name, label, 'diagnostics', '/coverage/typescript', 'Diagnostics', heading=heading)
    statuses = Counter(feature['status'] for feature in suite['features'])
    counts = (statuses['pass'], statuses['fail'], suite['summary']['untested_features'])
    if sum(counts) != suite['summary']['features']:
        raise ValueError(f'Incomplete inventory for {name}')
    scope = {'c': 'TC3 · Clauses 5–7', 'python': 'Syntax & APIs', 'javascript': 'Test262 files'}
    return scorecard(name, 'Inventory' if detail else label, counts,
                     reference=suite_reference(name, suite),
                     url=None if detail else f'/coverage/{name}', heading=heading,
                     scope='' if detail else scope.get(name, ''),
                     link=lambda state, text: evidence_ui.link(name, text, state=state))


def explorer(name, suite, measured, *, label=None, units=None):
    groups = evidence_ui.groups(name, suite, measured)
    depth_options = ''.join(f'<option value="{key}">{escape(group["title"].capitalize())} ({len(group["indices"]):,})</option>'
                            for key, group in groups.items())
    depth = (f'<label>Case coverage<select id="{name}-depth"><option value="all">All cases</option>'
             f'{depth_options}</select></label>') if depth_options else ''
    outcomes = ''
    for key, counts in suite['summary'].get('backends', {}).items():
        for state, field in [('pass', 'passed'), ('fail', 'failed')]:
            if counts[field]:
                outcomes += f'<option value="{escape(key)}:{state}">{escape(key)} · {field}</option>'
    label = label or SUITES[name][0]
    units = units or ("eligible Test262 files" if name == "javascript" else "inventory features")
    if name == "cui":
        units = "binding functions"
    if name == "three":
        units = "named exports"
    if name in {"raylib", "raygui"}:
        units = "public functions"
    if name in {"json", "xml"}:
        units = "grammar productions"
    if name in PY_LIB_SUITES:
        units = "public names"
    if name == "direct2d":
        units = "interface methods and functions"
    if name == "libgdx":
        units = "public declarations"
    if name == "python":
        units = "inventory entries"
    if name == "java":
        units = "JLS sections"
    options = "".join(f"<option>{escape(c)}</option>" for c in suite["categories"])
    return f'''<details id="{name}-features" class="feature-explorer" data-suite="{name}">
      <summary>Explore all {suite['summary']['features']:,} {label} {units}</summary>
      <div class="toolbar">
        <label>Find a feature<input id="{name}-query" type="search" placeholder="Feature, definition or case ID" /></label>
        <label>Category<select id="{name}-category"><option value="all">All categories</option>{options}</select></label>
        <label>Evidence state<select id="{name}-state"><option value="all">All states</option><option value="pass">Passing cases</option><option value="fail">Failing cases</option><option value="untested">Untested</option></select></label>
        {depth}
        <label>Case result<select id="{name}-outcome"><option value="all">All results</option><option value="pass">Passed</option><option value="fail">Failed</option>{outcomes}</select></label>
        <button type="button" id="{name}-reset">Reset</button><output id="{name}-count" aria-live="polite"></output>
      </div>
      <div class="table-wrap coverage-list" role="region" aria-label="{label} feature matrix" tabindex="0">
        <table id="{name}-table" class="feature-table"><thead><tr><th scope="col">Inventory feature / definition</th><th scope="col">Category</th><th scope="col">Evidence state / cases</th></tr></thead><tbody></tbody></table>
      </div>
      <p id="{name}-empty" hidden>No features match these filters.</p>
      <noscript><p>Enable JavaScript to search the feature matrix. The complete report is embedded in this page as <code>#snapshot-data</code>.</p></noscript>
    </details>'''


def reference_comparison(suite):
    if suite["name"] != "javascript":
        return ""
    summary = suite["summary"]
    passed = summary["passed"]
    comparable = passed + summary["failed"]
    if not comparable or not summary.get("unresolved"):
        return ""
    return (f'<p><strong>Reference agreement · {passed:,} / {comparable:,} '
            f'({100 * passed / comparable:.2f}%).</strong> This compares files with a usable '
            'reference result. The inventory and case pass rate include unresolved files in their totals.</p>')


def failure_detail(result):
    detail = result.get("detail", "Failed registered assertions")
    return escape("\n".join(line.rstrip() for line in detail.splitlines()))


def figure(value):
    """At most three significant digits, with thousands separators."""
    if not value:
        return "0"
    places = 2 - math.floor(math.log10(abs(value)))
    text = f"{round(value, places):,.{max(places, 0)}f}"
    return text.rstrip("0").rstrip(".") if "." in text else text


def performance_table(caption, columns, rows):
    head = "".join(f'<th scope="col">{title}</th>' for title in columns)
    body = "".join(
        f'<tr><th scope="row">{escape(label)}</th>' +
        "".join(f'<td data-label="{title}">{value}</td>' for title, value in zip(columns[1:], cells)) +
        "</tr>" for label, cells in rows)
    return (f'<div class="table-wrap"><table class="inventory" aria-label="{caption}">'
            f'<thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>')


def python_performance():
    report = json.loads((SITE / "assets/python-benchmarks.json").read_text())
    compiled = [escape(case["label"]) for case in report["cases"].values()
                if case["execution"]["ZX03 JIT"]["jit"]["iterations"]]
    active = ", ".join(compiled) or "none"
    medians = [case["medians_ms"] for case in report["cases"].values()]

    def faster(tier):
        return sum(row[tier] < row["CPython"] for row in medians)

    twice = sum(2 * row["ZX03 JIT repeat"] <= row["CPython"] for row in medians)

    def timings(caption, tiers):
        rows = [(case["label"], [f'{case["medians_ms"][tier]:.2f} ms' for tier in tiers])
                for case in report["cases"].values()]
        return performance_table(caption, ["Workload", *tiers], rows)

    source = timings("Python source launch medians", ["CPython", "ZX03 first", "ZX03 repeat",
                                                       "ZX03 JIT first", "ZX03 JIT repeat"])
    prebuilt = timings("Prebuilt ZX Python medians", ["CPython", "ZX03", "ZX03 JIT", "ZX03 AOT"])
    return (f'<h2 id="python-benchmark">Python core performance</h2>'
            f'<p>Median time from launch to exit over {report["runs"]} runs per workload and runtime on '
            f'{escape(report["system"])} {escape(report["machine"])}. Lower times are faster. '
            f'CPython {escape(report["python"])} runs the source in isolated mode.</p>'
            '<h3>From Python source</h3>'
            f'<p>With default settings, ZX03 finished faster than CPython on '
            f'<strong>{faster("ZX03 first")} of {len(medians)}</strong> workloads on the first run and '
            f'<strong>{faster("ZX03 repeat")} of {len(medians)}</strong> on repeat runs. '
            f'With the loop JIT enabled, repeat runs took half the CPython time or less on '
            f'<strong>{twice} of {len(medians)}</strong> workloads.</p>'
            '<p><code>./ziran run file.py</code> checks the build on every launch. '
            'With an empty cache, the compiler starts CPython to parse the source, then builds the ZX03 image. '
            'Repeat runs reuse a verified image of the unchanged script. Every launch starts a new process. '
            'The JIT columns use <code>ZIRAN_ZX03_JIT=1 ./ziran run file.py</code> and include loop compilation.</p>'
            f'{source}<h3>Prebuilt ZX programs</h3>'
            '<p>ZX03 runs a saved image in the interpreter. ZX03 JIT opens the same image '
            'and compiles hot loops during the run. ZX03 AOT uses packaged native code. These times exclude '
            'building the image or package. The CPython column repeats the source measurement for comparison.</p>'
            f'{prebuilt}<p>Workloads with native loop iterations included {active}.</p>'
            '<p>Launch order rotates each round. Every run must match CPython’s output. '
            'Separate profiling runs verify which functions ran as native code. These programs exercise loops, '
            'lists, generators, dictionaries, strings and object methods. The Tk comparison below includes window creation and drawing.</p>'
            '<p><a href="/assets/python-benchmarks.json">Samples, profiles and hashes</a> · '
            '<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/benchmarks/python">Benchmark source</a></p>')


def tk_performance():
    report = json.loads((SITE / "assets/tk-benchmarks.json").read_text())
    runs = len(report["samples"]["CPython"])
    heap = report["execution"]["ZX03 AOT"]["heap"]
    rows = [(engine, [f'{report["medians"][engine][key]:.2f} ms' for key in
             ("first_window_ms", "updates_ms", "launch_to_exit_ms", "process_cpu_ms")])
            for engine in ("CPython", "Cython", "ZX03", "ZX03 AOT")]
    table = performance_table("Python Tk medians", ["Runtime", "First window", "120 updates", "Launch to exit", "Process CPU"], rows)
    return (f'<h2 id="tk-benchmark">Python and Tk performance</h2>'
            f'<p>Median of {runs} launches per runtime on Linux {escape(report["platform"])} with Tk {escape(report["tk"])} and Xvfb. '
            f'The same Python program ran under CPython {escape(report["python"])}, Cython {escape(report["cython"])} with embedded CPython, '
            'the ZX interpreter with a saved ZX03 image, and an ahead-of-time (AOT) build of the same image. '
            'Compilation is excluded. Lower times are faster.</p>'
            f'{table}<p>First window ends after the initial Tk update. Each button invocation changes the label, moves 20 rectangles '
            'and flushes idle drawing tasks. Separate validation runs compared final widget state and all 480 × 320 RGB pixels. '
            f'The ZX03 AOT validation recorded {report["execution"]["ZX03 AOT"]["compiled"]:,} compiled calls and '
            f'{report["execution"]["ZX03 AOT"]["interpreted"]:,} interpreted calls. '
            f'In separate validation runs, ZX03 AOT allocated {heap["allocated_objects"]:,} VM objects and spent '
            f'{heap["gc_ns"] / 1e6:.2f} ms in garbage collection. '
            'These counts exclude Tk’s own allocations. '
            'Process CPU includes user and system time over the whole launch, excluding the separate Xvfb server. '
            'Each column reports an independent median for this Tk application.</p>'
            '<p><a href="/assets/tk-benchmarks.json">Samples and hashes</a> · '
            '<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/benchmarks/tk">Benchmark source</a></p>')


def performance(name):
    if name == "python":
        return python_performance() + tk_performance()
    if name not in {"xterm", "marked"}:
        return ""
    report = json.loads((SITE / "assets/module-performance.json").read_text())
    module = report[name]
    library = "xterm.js" if name == "xterm" else "Marked"
    upstream = f'{library} {report["references"]["@xterm/headless" if name == "xterm" else "marked"]} · Node'
    runtimes = (("reference", upstream), ("native", "Ziran native"), ("zx", "Ziran ZX interpreter"))
    memory = lambda run: figure(run["peak_rss_kib"] / 1024)
    # One unit per table, chosen so the smallest median still reads as a whole figure.
    edits = [(label, mode, run) for key, label in runtimes if key in module["edit"]
             for mode, run in module["edit"][key].items()]
    scale, unit = (1000, "µs") if min(run["median_ms"] for _, _, run in edits) < 1 else (1, "ms")
    reused = "rows" if name == "xterm" else "blocks"
    edit_rows = [(f"{label} · {mode}",
                  (figure(run["median_ms"] * scale), figure(run["p95_ms"] * scale),
                   figure(run["edits_per_second"]), memory(run),
                   f'{run["min_reused"]} / {run["total"]}' if "total" in run else "–"))
                 for label, mode, run in edits]
    bulk = [(label, module["bulk"][key]) for key, label in runtimes]
    slowest = max(run["median_ms"] for _, run in bulk)
    bulk_scale, bulk_unit = (1000, "µs") if slowest < 10 else (1, "ms")
    size = figure(bulk[0][1]["bytes"] / 1000)
    bulk_rows = [(label, (figure(run["megabytes_per_second"] * 1000),
                          figure(run["median_ms"] * bulk_scale), memory(run)))
                 for label, run in bulk]
    if name == "xterm":
        editing = ("One character changes on row ten of an 80 × 24 terminal and its rows are drawn again. "
                   "The full run refreshes every row. xterm.js draws rows only in a browser, "
                   "so this table has no upstream row.")
        output = (f"{size} kB of colored lines with wide characters is written to an 80 × 24 terminal "
                  "that has no view attached.")
        bulk_title = "Output throughput"
    else:
        editing = ("One paragraph changes in a Markdown document. The full run reparses the entire source, "
                   "as Marked does.")
        output = (f"A {size} kB document with headings, lists, tables, code and reference links "
                  "is parsed to HTML.")
        bulk_title = "Parsing throughput"
    sampling = report["sampling"]
    edit_table = performance_table(
        "Editing latency",
        ("Runtime and mode", f"Median ({unit})", f"p95 ({unit})", "Edits per second",
         "Peak memory (MiB)", f"Reused {reused} (minimum)"), edit_rows)
    bulk_table = performance_table(
        bulk_title,
        ("Runtime", "Throughput (kB/s)", f"Median per input ({bulk_unit})", "Peak memory (MiB)"),
        bulk_rows)
    return f'''<details id="performance"><summary>Performance</summary>
      <h3>Editing latency</h3>
      <p>{editing} Every row produced identical output on each measured edit.</p>
      {edit_table}
      <h3>{bulk_title}</h3>
      <p>{output} All three produced identical output.</p>
      {bulk_table}
      <p>Measured on {escape(report["cpu"])} · {escape(report["platform"])} · {escape(report["measured"][:10])}.
      Each of {sampling["samples"]} samples repeats its step until {sampling["minimum_sample_ms"]} ms have passed,
      after {sampling["warmup_steps"]} warm-up steps. Memory is the peak of the entire process, including
      the Node runtime for {library}. These measurements are separate from API coverage.</p>
      <p><a href="/assets/module-performance.json" download>Download timings</a> ·
      <a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/benchmarks/modules">Reproduce the benchmark</a></p>
    </details>'''


def section(name, suite, measured):
    label, title, description = SUITES[name]
    s = suite["summary"]
    rows = []
    docs = python_references(name, suite) if name in PY_LIB_SUITES else {}
    for category, counts in suite["categories"].items():
        cells = ''
        for key, state in [('total', 'all'), ('passing', 'pass'), ('failing', 'fail'), ('untested', 'untested')]:
            value = evidence_ui.count(name, counts[key], state=state, category=category)
            cells += f'<td data-label="{key.title()}">{value}</td>'
        heading = escape(category)
        if category in docs:
            heading = f'<a data-module="{heading}" href="{escape(docs[category])}">{heading}</a>'
        rows.append(f'<tr><th scope="row">{heading}</th>{cells}</tr>')
    failures = "".join(f"<li><code>{escape(r['id'])}</code><pre>{failure_detail(r)}</pre></li>" for r in suite["results"] if r["status"] == "fail")
    unresolved_results = [r for r in suite["results"] if r["status"] == "unresolved"]
    unresolved_details = ('<details><summary>Unresolved reference results</summary><ul>' +
                          ''.join(f"<li><code>{escape(r['id'])}</code><pre>{failure_detail(r)}</pre></li>" for r in unresolved_results) +
                          '</ul></details>') if unresolved_results else ''
    recognition = ""
    if "recognition" in suite:
        r = suite["recognition"]
        recognition = f'''<h3>Property recognition · {r['recognized']} / {r['total']}</h3><p>{r['percent']:g}% of property names have implementation branches. Partial value support counts as recognized; this does not measure rendering or complete value grammars.</p><details><summary>Recognized property names</summary><p><code>{escape(', '.join(r['names']))}</code></p></details>'''
    backends = suite["summary"].get("backends", {})
    backend_names = {}
    backend_label = "Backend"
    if name in {"java", "python", "raylib", "raygui", "direct2d"}:
        backend_label = "Stage"
        backend_names = {"compile": f"{label} to ZX", "zx": "ZX interpreter",
                         "portable": "Portable JavaScript interpreter", "native": "Native executable"}
    if name in {"marked", "xterm"}:
        frontend_names = {"c": "C", "ts": "TypeScript", "lua": "Lua"}
        backend_label = "Frontend and runtime"
        for key, language in frontend_names.items():
            backend_names[key] = backend_names[f"{key}-zx"] = f"{language} · ZX"
            backend_names[f"{key}-native"] = f"{language} · Native"
    if name in PY_LIB_SUITES:
        backend_label = "Language and runtime"
        backend_names = {
            "py-zx": "Python · ZX",
            "py-native": "Python · Native",
            "ts-zx": "TypeScript · ZX",
            "js-zx": "JavaScript · ZX",
            "java-zx": "Java · ZX (C99 comparison binding)",
            "lua-zx": "Lua · ZX",
            "c-zx": "C · ZX",
        }
    if name in {"json", "xml"}:
        backend_label = "Language and runtime"
        for frontend, language in (("c", "C"), ("java", "Java"),
                                   ("typescript", "TypeScript"), ("javascript", "JavaScript"),
                                   ("lua", "Lua"), ("python", "Python")):
            for runtime, title in (("zx", "ZX"), ("portable", "Portable"),
                                   ("native", "Native"), ("native-dom", "Native DOM host")):
                backend_names[f"{frontend}/{runtime}"] = f"{language} · {title}"
    backend_rows = "".join(f'<tr><th scope="row">{escape(backend_names.get(k, k))}</th><td>{evidence_ui.count(name, v["passed"], outcome=k + ":pass")}</td><td>{evidence_ui.count(name, v["failed"], outcome=k + ":fail")}</td></tr>' for k, v in backends.items())
    backend_table = f'<h3>Execution backends</h3><div class="table-wrap"><table aria-label="{label} backend results"><thead><tr><th scope="col">{backend_label}</th><th scope="col">Passed</th><th scope="col">Failed</th></tr></thead><tbody>{backend_rows}</tbody></table></div>' if backends else ""
    evidence = []
    for item in measured.get("inputs", []):
        path = escape(item["path"])
        # Modified/untracked files have no immutable source link for these bytes.
        source_url = item.get("source_url") or f'https://git.waozi.xyz/ziran/ziran/src/commit/{measured["commit"]}/{item["path"]}'
        link = f'<code>{path}</code>' if name == "cui" or item["modified"] else f'<a href="{escape(source_url)}">{path}</a>'
        note = " · local source changes" if item["modified"] else ""
        evidence.append(f'<li>{link}{note}<code class="digest">SHA-256 {item["sha256"]}</code></li>')
    sources = "".join(f'<li><a href="{escape(reference_source_url(x))}">{escape(x["name"])}</a><code class="digest">SHA-256 {x["sha256"]}</code></li>' for x in suite["sources"])
    if name == "cui":
        sources = "".join(f'<li>{escape(x["name"])}<code class="digest">SHA-256 {x["sha256"]}</code></li>'
                          for x in suite["sources"])
    if name == "typescript":
        repository = escape(suite["sources"][0]["definitions"])
        pin = evidence_ui.profiles()['diagnostics']['reference']
        tests = f"https://github.com/{pin['repo']}/tree/{pin['revision']}/tests/cases/conformance"
        sources += (f'<li><a href="{escape(tests)}">Diagnostic conformance tests</a></li>'
                    f'<li><a href="{repository}/internal/bundled/libs">ESNext library declarations</a></li>'
                    f'<li><a href="{repository.replace("/tree/", "/blob/")}/internal/ast/kind_generated.go">AST syntax kinds</a></li>')
    excluded = suite.get("excluded", [])
    if name == "javascript":
        excluded = [{**item, "url": item["url"].replace("/blob/", "/tree/")} for item in excluded]
    exclusion_rows = "".join(f'<li><a href="{escape(x["url"])}">{escape(x["name"])}</a>: {escape(x["reason"])}</li>' for x in excluded)
    excluded_count = sum(x.get("count", 1) for x in excluded)
    exclusions = f'<details><summary>Reference exclusions · {excluded_count:,}</summary><ul>{exclusion_rows}</ul></details>' if excluded else ""
    inputs = f'<details id="{name}-inputs"><summary>{label} inputs and source hashes</summary><ul class="evidence">{"".join(evidence)}</ul></details>' if evidence else ""
    sampling = ""
    if name == "javascript":
        sample = suite["sampling"]
        engines = Counter(result.get("reference") for result in suite["results"]
                          if result["status"] != "unresolved")
        sampling = (f'<p>Seed {sample["seed"]} · {sample["selected"]:,} selected / '
                    f'{sample["eligible"]:,} eligible files · {sample["eligible"] - sample["selected"]:,} unsampled · '
                    f'{sample["excluded_files"]:,} excluded / {sample["eligible"] + sample["excluded_files"]:,} total Test262 JavaScript files. '
                    f'{s.get("unresolved", 0)} selected cases have no usable reference and remain untested in the comparison inventory. '
                    'The inventory percentage measures how many eligible test files ran against a usable reference. '
                    f'V8 established the expected count of {engines[None] + engines["core-js"]:,} files, '
                    f'{engines["core-js"]:,} of them with core-js polyfills for declared proposals. '
                    f'JavaScriptCore established {engines["jsc"]:,} and engine262 {engines["engine262"]:,}.</p>')
    if measured.get("freeze"):
        freeze = measured["freeze"]
        frozen_inputs = ("the compiler, interpreter, Three module, probe image, reference observations, native runtime and headers"
                         if name == "three" else "the compiler, interpreters, reference bundles, native runtime and headers")
        if name == "xml":
            frozen_inputs = "the compiler and XML reference observations"
        sampling += ('<details><summary>Validated frozen execution artifacts</summary>'
                     f'<p>Source hashes matched before and after freezing {frozen_inputs}. '
                     'These artifacts remained unchanged through case execution.</p><ul>' +
                     ''.join(f'<li>{escape(key)}<code class="digest">SHA-256 {value}</code></li>' for key, value in freeze["artifacts"].items()) +
                     f'</ul><p class="digest">Capture SHA-256 {freeze["capture_sha256"]}</p></details>')
    unresolved = f'; {s["unresolved"]} unresolved' if s.get("unresolved") else ""
    units = "eligible Test262 files" if name == "javascript" else "inventory features"
    if name == "cui":
        units = "binding functions"
    if name == "three":
        units = "named exports"
    if name in {"raylib", "raygui"}:
        units = "public functions"
    if name in {"json", "xml"}:
        units = "grammar productions"
    if name in PY_LIB_SUITES:
        units = "public names"
    if name == "direct2d":
        units = "interface methods and functions"
    if name == "libgdx":
        units = "public declarations"
    if name == "python":
        units = "inventory entries"
    if name == "java":
        units = "JLS sections"
    gallery = ''
    if name == "python":
        programs = len({r['id'].split('.py-')[0] for r in suite['results']})
        gallery = f'<a href="#python-benchmark">Core benchmark</a><a href="#tk-benchmark">Tk benchmark</a><a href="/docs/python">Python frontend guide and limitations →</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/python/programs">View {programs} Python programs →</a>'
    if name == "java":
        gallery = '<a href="/docs/java">Java frontend guide →</a><a href="/coverage/libgdx">libGDX API coverage →</a>'
    if name in {"raylib", "raygui"}:
        gallery = f'<a href="https://git.waozi.xyz/ziran/raylib">C99 module →</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/{name}/cases.c">View the comparison program →</a>'
    if name == "direct2d":
        gallery = '<a href="https://git.waozi.xyz/ziran/direct2d">C99 module →</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/direct2d/cases.c">View the comparison program →</a>'
    if name == "libgdx":
        replay = suite['replay']
        gallery = '<a href="/docs/libgdx#play-petal-catch">Play Petal Catch from the SDK →</a><a href="/coverage/java">Java language coverage →</a>'
        sampling = (f'<p>The separate game replay compared {replay["ticks"]} ticks at '
                   f'{replay["checkpoints"]} checkpoints per client and found '
                   f'{len(replay["mismatches"])} differences.</p>')
    if name in FRAMEWORKS:
        gallery += f'<a href="{FRAMEWORKS[name][1]}">Try the {label} live example →</a>'
    if name in GALLERIES:
        gallery += f'<a href="/{name}">Browse all {label} examples →</a>'
    if name in PY_LIB_SUITES:
        gallery += '<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/examples/python-libs">Multi-language C99 examples →</a>'
    if name == "tkinter":
        gallery += '<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/tkinter/behavior.py">View the Tkinter program →</a>'
    examples_drilldown = ""
    if name in PY_LIB_EXAMPLES:
        py_ex, ts_ex, js_ex, lua_ex, c_ex = PY_LIB_EXAMPLES[name]
        implementation = ("Compiled Python calls the system Tcl/Tk libraries. Other languages use the portable C99 bindings."
                          if name == "tkinter" else
                          "All six languages use the same C99 adapter and shared Ziran modules.")
        examples_drilldown = (
            f'<details><summary>Use in Python, TypeScript, JavaScript, Lua, Java &amp; C</summary>'
            f'<p>{implementation} Java calls the C99 probe through a named binding. Its results cover that binding only.</p>'
            f'<p><strong>Python</strong></p><pre><code>{escape(py_ex)}</code></pre>'
            f'<p><strong>TypeScript</strong></p><pre><code>{escape(ts_ex)}</code></pre>'
            f'<p><strong>JavaScript</strong></p><pre><code>{escape(js_ex)}</code></pre>'
            f'<p><strong>Lua</strong></p><pre><code>{escape(lua_ex)}</code></pre>'
            f'<p><strong>C</strong></p><pre><code>{escape(c_ex)}</code></pre>'
            f'<p><strong>Java</strong></p><pre><code>import coverage.Probe;\npublic class Main {{\n  public static void main(String[] args) {{ Probe.run(); }}\n}}</code></pre>'
            f'<p>The coverage runner generates <code>probe.c</code> with the observations above and a <code>Probe.run()</code> export. Its <code>java.bindings</code> file contains <code>coverage.Probe ./probe.c</code>. See <a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/pylibs/run.ts">the runnable six-language comparison drivers</a>.</p>'
            f'</details>'
        )
    timestamp = measured["generated_at"]
    source_link = f'<a href="#{name}-inputs">Source hashes</a>' if inputs else ''
    return f'''<section id="{name}" aria-labelledby="{name}-title">
      <div class="suite-overview">
        <div>
          <h1 id="{name}-title">{title}</h1>
          <p><strong>{s['tested_features']:,} / {s['features']:,} {units} exercised.</strong> {s['passed']:,} / {s['cases']:,} cases passed, {s['failed']:,} failed{unresolved}.</p>
          <nav class="report-links" aria-label="{label} evidence">
            <a href="#{name}-features">Search inventory</a>
            <a href="#{name}-failures">Inventory failures ({s['failed']:,})</a>
            {consumer_links(name)}
            {source_link}{gallery}
          </nav>
          {evidence_ui.related_checks(name)}
          <details><summary>Measurement details</summary>
            <p>{description}</p>
            {javascript_assertions(suite)}{reference_comparison(suite)}
            {evidence_ui.depth(name, suite, measured)}{evidence_ui.overview(name, suite, measured)}
            {sampling}
            <p class="measurement"><time datetime="{timestamp}">{timestamp.replace('T', ' ').replace('Z', ' UTC')}</time> · {reference_link(name, suite)}</p>
          </details>
          {examples_drilldown}
        </div>
        {card(name, suite, detail=True)}
      </div>
      <h2>Inventory by category</h2>
      <div class="table-wrap"><table class="inventory" aria-label="{label} inventory categories"><thead><tr><th scope="col">Category</th><th scope="col">Total</th><th scope="col">Passing</th><th scope="col">Failing</th><th scope="col">Untested</th></tr></thead><tbody>{"".join(rows)}</tbody></table></div>
      {recognition}{backend_table}
      {performance(name)}
      <details id="{name}-failures" class="case-failures"><summary>Observed failures · {s['failed']}</summary><ul>{failures or '<li>None observed.</li>'}</ul></details>
      {unresolved_details}{explorer(name, suite, measured)}
      <details><summary>Pinned {label} reference sources</summary><ul class="evidence">{sources}</ul></details>
      {exclusions}
      <p class="muted">Measured checkout base <code>{measured['commit']}</code>. Local source changes, where present, are identified by exact input hashes below. This is a saved local measurement, not a CI result.</p>
      {inputs}
    </section>'''


def validated_capture(suite):
    measurement = suite.get("measurement")
    if measurement is None:
        return None
    expected_artifacts = {
        **{name: {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so"}
           for name in PY_LIB_SUITES},
        "requests": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so", "zx-modules.so"},
        "json": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so", "lua_worker", "lua_module", "lua_wasm"},
        "xml": {"compiler", "reference"},
        "javascript": {"compiler", "runner", "worker", "reference", "engine262", "native_runtime", "native_headers"},
        "python": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so"},
        "raygui": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "raylib": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "direct2d": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "java": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "typescript": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "three": {"compiler", "runner", "module", "image", "reference", "native_runtime", "native_headers"},
    }.get(suite["name"])
    if suite["name"] == "raygui" and any(
            "browser" in result.get("backends", {}) for result in suite["results"]):
        expected_artifacts |= {"browser_worker", "controls_image", "controls_web_html",
                               "controls_web_js", "controls_web_image"}
    if suite["name"] == "raylib" and any(
            "browser" in result.get("backends", {}) for result in suite["results"]):
        expected_artifacts |= {
            "audio_provider", "audio_browser_worker", "audio_image", "audio_web_html",
            "audio_web_js", "audio_web_image", "audio_web_module", "audio_web_wasm"}
    if suite["name"] == "raylib":
        if any(result["id"].startswith("cases.c-") and "browser" in result.get("backends", {})
               for result in suite["results"]):
            expected_artifacts |= {"graphics_image", "graphics_web_html", "graphics_web_js",
                                   "graphics_web_image"}
        for program in ("window", "managed", "borderless"):
            if any(result["id"].startswith(f"{program}.c-") for result in suite["results"]):
                expected_artifacts.add("window_provider")
                expected_artifacts.update(f"{program}_{suffix}" for suffix in
                                          ("image", "web_html", "web_js", "web_image"))
    if (expected_artifacts is None
            or measurement.get("validated_before_and_after_freeze") is not True
            or measurement.get("artifacts_stable") is not True
            or set(measurement.get("artifacts", {})) != expected_artifacts
            or not all(re.fullmatch("[a-f0-9]{64}", value) for value in measurement["artifacts"].values())):
        raise ValueError("Invalid frozen coverage measurement")
    capture = measurement["capture"]
    canonical = json.dumps(capture, separators=(",", ":"), ensure_ascii=False).encode()
    if hashlib.sha256(canonical).hexdigest() != measurement.get("capture_sha256"):
        raise ValueError("Frozen capture digest mismatch")
    if (capture.get("suite") != suite["name"] or not capture.get("inputs")
            or len({item["path"] for item in capture["inputs"]}) != len(capture["inputs"])
            or not all(re.fullmatch("[a-f0-9]{64}", item["sha256"]) for item in capture["inputs"])):
        raise ValueError("Invalid frozen source inputs")
    return capture


def update(report_path, inputs_path=None):
    report = json.loads(report_path.read_text())
    if inputs_path is None:
        suite, = report["suites"]
        baseline = validated_capture(suite)
        if baseline is None:
            raise ValueError("--inputs is required without a validated frozen measurement")
    else:
        baseline = json.loads(inputs_path.read_text())
        suite, = [s for s in report["suites"] if s["name"] == baseline["suite"]]
    name = baseline["suite"]
    frozen = validated_capture(suite)
    if frozen is not None:
        if frozen != baseline:
            raise ValueError("Provided inputs differ from the validated frozen capture")
    else:
        if report["commit"] != baseline["commit"]:
            raise ValueError("Report checkout base differs from captured input base")
        current = {x["path"]: x["sha256"] for x in capture(name)["inputs"]}
        recorded = {x["path"]: x["sha256"] for x in baseline["inputs"]}
        changed = sorted(path for path in current.keys() | recorded.keys()
                         if current.get(path) != recorded.get(path))
        if changed:
            raise ValueError(f"Inputs changed during/after measurement; rerun: {changed}")
    measured = {**baseline, "generated_at": report["generated_at"]}
    if frozen is not None:
        measured["freeze"] = {key: value for key, value in suite["measurement"].items() if key != "capture"}
    if (SITE / 'coverage' / f'{name}.html').is_file():
        evidence_ui.record_comparison(name, read_snapshot(name), suite, measured)
    write_suite(name, suite, measured)
    print(f"Refreshed {name}: {suite['summary']['tested_feature_percent']}% inventory exercised")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    rebuild = commands.add_parser("render", help="Rebuild the index, suite pages and method from saved measurements")
    rebuild.add_argument("--seed-history", action="store_true", help="Compare each suite with its previous published run")
    before = commands.add_parser("capture", help="Capture inputs immediately before running a suite")
    before.add_argument("suite", choices=SUITES)
    before.add_argument("--output", type=Path, required=True)
    after = commands.add_parser("update", help="Refresh one suite, preserving other saved measurements")
    after.add_argument("--report", type=Path, required=True)
    after.add_argument("--inputs", type=Path)
    args = parser.parse_args()
    if args.command == "capture":
        if args.output.resolve().is_relative_to(ROOT):
            parser.error("Write measurement inputs outside the checkout")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(capture(args.suite), indent=2) + "\n")
    elif args.command == "render":
        render(seed_history=args.seed_history)
    else:
        update(args.report, args.inputs)
        render(refresh_all=False)


if __name__ == "__main__":
    main()
