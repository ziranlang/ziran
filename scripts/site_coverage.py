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
import sys
from string import Template
from urllib.parse import urlencode, urljoin

import coverage_evidence as evidence_ui
import coverage_validation as validation
import coverage_shards
import coverage_go
from coverage_provenance import HISTORICAL_COMPILER, original_input, published_inputs
import site_behavior
import site_assembly
import site_databases
import site_network_text
import site_numerics
import site_dates
import site_linux
import site_android
import site_evidence
import site_compatibility
import site_formula
import site_core_links
from site_frameworks import DEMOS, FRAMEWORKS, GALLERIES
from site_gallery import CUI_REFERENCE
from site_header import site_header
from site_core_links import consumer_links


ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / "site"
SUITES = {
    "tcpip": ("TCP/IP", "Dual-stack packet and stream checks", "A TypeScript ZX client exercises lwIP 2.2.1 through Ziran’s packet interface. Independent checks inspect IPv4 and IPv6 headers, UDP checksums, TCP SYN retransmission, loopback data and close behavior. These selected tests use no external network and do not claim full RFC conformance."),
    "ip": ("IP addresses", "IPv4, IPv6 and CIDR notation", "Selected address grammar, rendering and prefix rules from RFCs 3986, 5952, 4291 and 4632. Six languages compare C99 literal parsing, canonical forms and prefix membership with Python ipaddress. This measures address notation only. It does not establish packet or transport conformance."),
    "json": ("JSON", "RFC 8259 grammar", "Every named RFC 8259 ABNF rule remains in the inventory. Cases compare accepted and rejected texts and generated values with Node JSON.parse and JSON.stringify. TypeScript, JavaScript, Lua, Python, Java and C call the same portable C99 parser API on the ZX interpreter, portable JavaScript runtime and compiled native runner. A program runs on the C/Wasm web runtime instead of the JavaScript one when a web build picks it, as for Lua and Python. These grammar cases do not establish every prose requirement or each language's standard-library JSON API."),
    "xml": ("XML", "XML 1.0 grammar", "The inventory covers all 85 XML 1.0 Fifth Edition grammar productions, including six historical character rules. TypeScript, JavaScript, Lua, Python, Java and C use the native DOM host. Document cases compare rejection, root name, namespace, text and selected attributes with Chromium DOMParser. Expat supplies the reference for DTD syntax and entity replacement. In-memory external subsets and parsed entities compare acceptance and rejection only. The suite does not load external URLs or measure DTD validity, schemas or other runtimes."),
    "c": ("C99", "C99 language","C99 TC3 section inventory: every leaf section of clauses 5 (environment), 6 (language) and 7 (library), plus Annex B functions, macros, types and constants. Programs run first with the system C99 compiler. Ziran then checks diagnostics or runs the same program on the ZX interpreter, native executable and portable JavaScript interpreter. Unsupported libraries remain in the inventory. Section coverage does not establish full C99 conformance."),
    "javascript": ("JavaScript", "Test262 and global APIs", "Every pinned Test262 file counts. Executable cases compare the reference assertion count with ZX, native and portable web. Scripts use function bodies and modules retain their relative imports. Async cases must signal completion. Syntax checks compare parser errors. Module resolution checks require a matching dependency or export error before evaluation. Neither counts as a runtime check. Files outside the adapter and unresolved comparisons remain untested. Separate JavaScript programs check ESNext and DOM behavior against Node or Chromium. Console cases compare ZX output streams with Node. This sample does not establish full ECMAScript conformance."),
    "typescript": ("TypeScript", "TypeScript language","The inventory counts syntax, ESNext and DOM declarations, and every pinned conformance file. Type-only successes leave runtime APIs untested. Diagnostic samples are separate. The pinned TypeScript checker validates syntax and library usage. Type checks compare valid and invalid programs. Executable cases also compare ZX, native and portable output with the reference."),
    "python": ("Python", "Python 3.13 compatibility", "This inventory combines 92 abstract grammar alternatives, public builtins and their members, standard library modules and members, Tkinter and ttk exports, and four selected packages. Each entry has equal weight. An untested entry earns no passing credit. A passing row means its listed examples matched CPython output. It makes no claim about untested methods or inputs. Tk examples use a private Linux display and run on the ZX interpreter and native executable. Other examples also run on the engine a web build picks for them: the portable JavaScript interpreter, or the C/Wasm runtime on a page in headless Chromium. An example that reads standard input always uses the portable interpreter. The compiler uses CPython to parse the source. Saved images run independently."),
    "pascalscript": ("Pascal Script", "Pascal Script tokens", "Each named token in the pinned RemObjects TPSPasToken declaration counts once, excluding the end-of-file sentinel. Hand-written programs exercise selected behaviors through both .ps and .script. Each assigned program must build and print the expected output from both source and the saved ZX image. One program may exercise several tokens. Unassigned tokens remain untested. This measures examples of language behavior, not full grammar or library compatibility."),
    "go": ("Go", "Go grammar and standard library", "Each named grammar production and each selected standard library function or method counts once. All assigned examples must match Go on ZX, portable JavaScript and native execution. Untested entries stay in the total. Third-party packages are listed in the package evidence and excluded from this score."),
    "go-stdlib": ("Go libraries", "Go functions and methods in 59 packages", "Each exported function counts once, and so does each exported method of an exported type. The inventory includes the 16 public packages most imported by Go 1.27.4 standard library and command packages on Linux amd64, plus context, encoding/json, path, cmp and every other library that the Waozi server imports. Four of those are third-party: zeroconf, zstd, go-sqlite3 and chacha20poly1305. Every assigned program must match Go stdout on ZX, portable JavaScript and native execution. Untested entries stay in the total. Interface methods, types and other packages are outside this inventory."),
    "kotlin": ("Kotlin", "Kotlin grammar", "Each named parser rule counts once. A rule passes when its assigned programs match Kotlin/JVM 2.2.0 on the ZX interpreter, portable JavaScript interpreter and native executable. Multiple rules can share a program. This measures examples of syntax, not every alternative or standard library API."),
    "java": ("Java", "Java language","The inventory counts the most specific sections of chapters 3–18 of the Java SE 21 Language Specification. Each example runs on a reference JDK. Ziran compiles the same source to ZX and compares output on the ZX interpreter, portable JavaScript interpreter and native executable. A passing example covers only the behavior it exercises. Exported JDK types and their public and protected declarations count separately. libGDX has its own inventory."),
    "lua": ("Lua", "Lua language", "Each case compares output and exit status on ZX, native and browser C/Wasm with its reference interpreter. The manual inventory covers language sections, grammar alternatives, metamethods and standard libraries. LuaJIT adds separate extension checks. Exercising every entry does not establish full conformance or C ABI compatibility."),
    "libgdx": ("libGDX", "libGDX core API", "The inventory counts declared public classes, nested types, constructors, fields and method signatures in libGDX core. Each case compares Java and TypeScript compiled through the ZX interpreter, native and Chromium paths against upstream Java. The portable JavaScript runtime joins when a web build picks it. Passing cases exercise the listed inputs only. The API score excludes rendering, platform backends, Java language conformance and extensions."),
    "raygui": ("raygui", "raygui C API", "The inventory counts raygui 5.0 functions, types, fields and constants. A C99 program compares style, state, controls and offscreen rendering against the official header and raylib 6.2. The same program compiles to one ZX image and runs on the interpreter, portable JavaScript, packaged Chromium and native executable. Browser controls compare state and rendered pixels against the pinned reference. Each passing case covers its listed inputs."),
    "direct2d": ("Direct2D", "Direct2D and DirectWrite C API", "The inventory counts exported functions, types, fields, constants and methods declared by the Direct2D 1.0 and DirectWrite 1.0 C interfaces in the pinned MinGW-w64 headers. Inherited methods count once, under their declaring interface. One C99 program runs against the system Direct2D on Windows, whose observations are recorded and pinned by hash, and against the portable Ziran module. Each result must agree on the ZX interpreter, portable JavaScript interpreter and native executable. Geometry areas and lengths are rounded to whole units and other floating-point values to thousandths. Drawings into WIC bitmaps compare nonempty pixel bounds, coverage, centroid and mean color. These cases do not verify windows, text layout or glyph rendering. Each passing case covers only its listed inputs."),
    "raylib": ("raylib", "raylib C API", "The inventory counts raylib 6.2 functions, types, fields and constants. C99 programs run against the official Linux x86-64 release and the portable Ziran module. Graphics cases must agree on the ZX interpreter, portable JavaScript interpreter, packaged Chromium and native executable. Separate audio cases use the real Audio service on ZX and native, and a packaged application in private Chromium with trusted keyboard activation and the real AudioContext. Audio cases also compare final-mix callback order and removal of duplicate processors. Vector components are rounded to thousandths. Image cases compare dimensions, format and pixel checksums. Rotation compares channel totals within a rounding tolerance. Offscreen drawings compare nonempty pixel bounds, coverage, centroid and mean color with a private X11 reference. Input cases use automation events on a private 1280 × 1024 X11 display and compare keyboard labels, cursor transitions and presented pixels with packaged Chromium and Linux windows. Managed-window cases use a private 480 × 320 Xfwm display and packaged Chromium to compare maximize, minimize, restore, fullscreen and borderless behavior, including the browser fullscreen element and drawing buffer. OpenURL compares real loopback requests from isolated native Chromium launches and packaged web tabs, including the absence of a tab opener. Window cases also compare controller mappings, monitor names and UTF-8 clipboard text with independent readback. These cases do not verify physical speaker output or GPU acceleration. Each passing case covers only its listed inputs."),
    "love": ("LÖVE", "LÖVE API", "Pinned LÖVE 11.5 API modules, types, functions, callbacks, declared object methods and enum values across all modules. Compiled Lua exercises the C implementation on native Linux with private Xvfb and in headless Chromium with the browser C/Wasm and WebGL providers. Cases pass only when both backends pass. Unsupported APIs stay in the denominator. API coverage is separate from Lua language coverage; passing cases do not establish full LÖVE compatibility."),
    "xterm": ("xterm.js", "xterm.js terminal API", "The inventory combines the public declarations of the pinned browser and headless packages with the VT sequences registered by xterm.js. The same C terminal engine handles C, TypeScript and Lua calls. Probes compare buffer cells, control sequences, events, options and interaction results with the upstream terminal in Node or Chromium. Reading an option back measures its value. These tests do not establish visual equivalence or compatibility with every add-on."),
    "marked": ("Marked", "Marked Markdown API", "The inventory covers the pinned Marked module’s exports, public parser, lexer, renderer and extension methods, function properties, grammar and default options. C, TypeScript and Lua call one C implementation. The ZX interpreter and compiled native program must both match upstream Marked on each observation. CommonMark examples supply Markdown inputs for the comparison. The expected HTML comes from Marked."),
    "three": ("Three.js", "Three.js API", "Every named export of the pinned Three.js r180 module is in the inventory, including constants, static members, prototype members and public instance fields. Cases compare specific constructors, transforms, geometry and material settings with the upstream implementation. Ziran runs the C-backed API in the ZX interpreter and a compiled native executable. Passing a case describes just that operation. Pixel equivalence, add-ons and full class behavior are outside this measurement."),
    "html": ("HTML", "HTML engine", "Cases exercise the native HTML parser, form rules, input models and web APIs. A missing browser global fails its program before dependent calls run. Ten informational sections use document parsing only, with case IDs starting with reference-fragment-. These results do not establish browser conformance."),
    "css": ("CSS", "CSS engine", "Native computed declarations, logical box mappings, selectors, conditions, tokenization, numeric values, animation timing, gradient sampling, border painting and bounded grid track sizing/placement. Paired @supports queries test valid and invalid declarations and selectors. Media queries check recognition independently of device settings. Query results do not establish rendering support."),
    "react": ("React", "React API", "The inventory covers React production exports and component members, JSX and compiler runtimes, and the React DOM main, client, server, static and test utility entries. The same TSX component runs with React DOM and as a compiled ZX view in Chromium. The cases exercise state updates, keyed children, reducers, refs, memoization and element helpers. ZX provides its own root binding and component wrapper. A failed import counts as a compiler failure."),
    "react-native": ("React Native", "React Native API", "The inventory covers every export and declared member of the pinned React Native package, including component props, style properties and event types. The same TypeScript cases run on React Native\u2019s own JavaScript, with stand-ins for its Android host, and as a compiled ZX application in a private Linux window. Each answer must be identical. Cases cover animation, gestures, styles, events and platform services. Component props and types without a case stay Untested. Visual output and iOS services are outside this measurement."),
    "x-charts": ("MUI X Charts", "MUI X Charts API", "The inventory tracks public exports from the pinned @mui/x-charts entry. Chromium compares chart geometry, text and colors from the same TSX inputs using upstream MUI X Charts and Ziran. Each passing row covers the recorded examples only."),
    "mui": ("MUI", "Material UI API", "The inventory covers all public exports from the pinned Material UI entry. Chromium compares the same TSX with upstream Material UI and the ZX material module. Cases check selected interactions, accessible roles, element structure and layout. A passing case covers only its tested props and behavior."),
    "cui": ("CUI", "CUI headers and bindings", "Chromium runs the compiled ZX bindings with the CUI software renderer and checks pixels, layout, editing, input and focus. Native C tests exercise the pinned upstream engine and renderer directly. Each upstream result covers the behavior named by its case. Native checks do not establish that a declaration is exposed through a ZX binding."),
    "re": ("re", "re", "Pinned CPython 3.13 re public exports, Pattern and Match methods backed by a single 100% portable C99 engine under modules/python-re/re.c. Cases compare Python, TypeScript, Lua and C callers on ZX and native executables against CPython."),
    "pathlib": ("pathlib", "pathlib & os.path", "The inventory includes public names in pathlib and os.path on Linux. Tests exercise filesystem paths and the lexical rules of PurePosixPath and PureWindowsPath. Concrete WindowsPath construction raises UnsupportedOperation on Linux. Windows filesystem behavior remains untested. Cases compare Python, TypeScript, JavaScript, Java, Lua and C99 on ZX and native Python with CPython 3.13.5."),
    "collections": ("collections", "collections, heapq & bisect", "The inventory covers public exports and class members in collections, heapq and bisect. Tests exercise containers, text and ordering with selected inputs. Cases compare Python, TypeScript, JavaScript, Java, Lua and C99 on ZX and native Python with CPython 3.13.5."),
    "datetime": ("datetime", "datetime", "Pinned CPython 3.13 datetime public classes (date, time, datetime, timedelta, timezone) and formatting/parsing APIs implemented in portable C99 (datetime.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "struct": ("struct", "struct & base64", "Pinned CPython 3.13 struct and base64 binary packing/encoding APIs implemented in portable C99 (struct.c, base64.c). Cases compare Python, TypeScript, Lua and C callers against CPython."),
    "random": ("random", "random & statistics", "Pinned CPython 3.13 random (MT19937 PRNG) and statistics public APIs implemented in portable C99 (random.c, statistics.c). Cases compare Python, TypeScript, JavaScript, Lua, Java and C99 on Linux ZX, plus Python native, against CPython."),
    "requests": ("requests", "requests & urllib.parse", "Pinned Requests 2.32.3 and CPython 3.13 urllib.parse public exports (Request, PreparedRequest, Response, Session, URL parsing/quoting) implemented in portable C99 (requests.c, urllib_parse.c). Cases compare Python, TypeScript, JavaScript, Lua, Java and C99 callers on Linux ZX, plus Python native, against upstream Requests and CPython. Passing public-name probes do not establish every argument, state or transport option."),
    "numpy": ("NumPy", "NumPy & linalg", "The inventory tracks public names in NumPy 2.2.4, ndarray and numpy.linalg. Each name has one or more selected checks against upstream NumPy across Python, TypeScript, JavaScript, Lua, Java and C99 on Linux ZX, plus native Python. A namespace can be covered by a single operation, metadata check or error case. For example, f2py checks a parser utility and show_runtime checks argument rejection. The score does not establish full submodule, dtype or binary compatibility."),
    "itertools": ("itertools", "itertools & functools", "The inventory covers public itertools and functools names from CPython 3.13.5. Cases compare Python, TypeScript, JavaScript, Java, Lua and C99 on ZX and Python on the native backend with CPython."),
    "argparse": ("argparse", "argparse", "The inventory covers public argparse exports and class members. Tests exercise command-line parsing, subcommands, help formatters, namespaces and error handling with selected inputs. Cases compare Python, TypeScript, JavaScript, Java, Lua and C99 on ZX and native Python with CPython 3.13.5."),
    "tkinter": ("Tkinter", "Tkinter &amp; ttk", "The inventory counts public exports of tkinter, tkinter.ttk and tkinter.messagebox in CPython 3.13.5 and public members of their exported classes. Inherited methods run on each listed class. The ZX interpreter and a native Linux executable run the same Python program against Tcl/Tk 8.6. Each result is compared with CPython on a private display. Dialog cases invoke real Tk buttons. Other languages run ten separate C99 probes. The score covers the listed inputs and excludes other submodules, platforms and untested option combinations."),
}

SUITES.update({
    'compression': ('Compression', 'DEFLATE, zlib, gzip and LZ4', 'Each check groups related inputs. Every input and applicable encoder level must pass for the group to pass. These native C99 tests cover selected requirements. ZIP archives, LZ4 frames and other platforms are outside this score.'),
    'commonmark': ('CommonMark', 'CommonMark 0.31.2 sections and examples', 'Official specification examples compare the neutral Markdown core with exact specification HTML. Failures include serialization differences as well as behavior gaps; they do not all indicate different document semantics. Each specification heading has a separate authored comparison. The examples sample observable behavior and leave broader prose requirements unverified. Marked API expectations remain separate.'),
    'gfm': ('GFM', 'GFM sections and examples', 'All 677 examples from the published GFM 0.29-gfm specification compare exact HTML through the neutral Markdown core, using the upstream per-example extension protocol. Separate authored probes sample each heading. These results leave broader prose requirements, mixed extension settings and GitHub sanitization unverified. Default-profile and mixed-document reference differences remain <a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/standards/MARKDOWN.md">separate evidence with recorded limits</a>.'),
    'csv': ('CSV', 'RFC 4180 rules and checks', 'Selected RFC 4180 section 2 ASCII ABNF and equal-width validation checks use independent fields and legal output bytes. API-only empty-input and roundtrip conventions earn no conformance credit. Header and charset checks cover explicit header choices and the UTF-8 and US-ASCII profiles.'),
    'tsv': ('TSV', 'IANA TSV rules and checks', 'Selected record and field checks against the IANA text/tab-separated-values registration: header plus records, literal text, tabs as separators and equal field counts. Quoted CSV dialect behavior earns no standard credit. Media checks cover declared character sets and 7-bit and 8-bit transfer encodings.'),
    'yaml': ('YAML', 'PyYAML safe_load', 'The portable data reader is compared with PyYAML 6.0.2 on selected single documents, scalar values, block and flow collections, and invalid input. Rejection requires a ValueError. This profile excludes general tag construction, anchors, block scalars and serialization.'),
    'gnumeric': ('Gnumeric XML', 'Gnumeric XML · schema and checks',
                 'The project schema defines sheet names, typed cells, styles, merged ranges and row visibility. Import checks read an independently authored v10 document. Export checks inspect the compressed XML and sheet index of a new document. A separate C reader checks valid and invalid XML fragments for named declarations. These samples leave full document validity and chart rendering unmeasured.'),
    'ods': ('ODS', 'ODS · schema and checks',
            'OpenDocument 1.2 Parts 1–3 define the spreadsheet, formula and package checks. Import uses an independently authored document. Export checks inspect a new document’s content, styles, MIME stream and manifest. Named schema declarations count separately from file checks. The examples leave charts, encryption and most OpenFormula functions untested.'),
    'xlsx': ('XLSX', 'XLSX · schema and checks',
             'Import includes Strict and Transitional SpreadsheetML probes. Export checks inspect a separately generated workbook. Drawings and most formula behavior remain unmeasured.'),
})

DOCUMENT_FORMATS = ('txt', 'pdf', 'docx', 'pptx', 'odt', 'odp')
DOCUMENT_SUITES = (*DOCUMENT_FORMATS, 'csv', 'tsv', 'commonmark', 'gfm', 'ods', 'xlsx')
SUITES.update({
    'txt': ('Plain text', 'UTF-8 decoding and encoding',
            'RFC 3629 grammar boundaries, mixed-width text and malformed input. Each valid input must decode to the reference text, round-trip byte for byte and report its exact byte length.'),
    'pdf': ('PDF', 'PDF reader',
            'Existing PDF documents. Creating a PDF or previewing an authored page does not count as reading an attachment.'),
    'docx': ('DOCX', 'WordprocessingML reader',
             'Word documents. Schema entries without a matching reader observation remain untested.'),
    'pptx': ('PPTX', 'PresentationML reader',
             'PowerPoint presentations. Reading slide content does not establish visual layout fidelity.'),
    'odt': ('ODT', 'OpenDocument text reader',
            'Text documents and shared OpenDocument declarations. Reading text does not establish pagination or style fidelity.'),
    'odp': ('ODP', 'OpenDocument presentation reader',
            'Presentations and shared OpenDocument declarations. Reading slide content does not establish drawing or animation fidelity.'),
})

PY_LIB_SUITES = {
    "re", "pathlib", "collections", "datetime", "struct",
    "random", "requests", "numpy", "itertools", "argparse", "tkinter",
}

for name in PY_LIB_SUITES - {"tkinter"}:
    label, scope, _ = SUITES[name]
    SUITES[name] = (label, scope,
        "The pinned inventory counts public exports of the listed reference modules and public members of exported classes and additional classes listed in refresh.py. Untested names remain in the denominator. All six languages use the C99 modules. Each case compares its normalized output with the reference Python implementation. Only Python also measures a native executable here. Numeric comparisons use the case tolerance, defaulting to 1e-6. A passing row describes its listed inputs, not every method, overload, submodule or binary interface.")

def python_library_examples(name):
    directory = Path("examples/python-libs/entries") / name
    base = f"https://git.waozi.xyz/ziran/ziran/src/branch/master/{directory}"
    files = (
        ("python", "Python", "main.py", "python"),
        ("ts", "TypeScript", "main.ts", "typescript"),
        ("js", "JavaScript", "main.js", "javascript"),
        ("lua", "Lua", "main.lua", "lua"),
        ("java", "Java", "Main.java", "java"),
        ("c", "C", "main.c", "c"),
    )
    tabs = []
    panels = []
    for index, (lang_id, language, filename, prism_lang) in enumerate(files):
        source = (ROOT / directory / filename).read_text().rstrip()
        tab_id = f"{name}-example-tab-{lang_id}"
        panel_id = f"{name}-example-panel-{lang_id}"
        selected = "true" if index == 0 else "false"
        tabindex = "0" if index == 0 else "-1"
        hidden = "" if index == 0 else " hidden"
        tabs.append(
            f'<button type="button" role="tab" id="{tab_id}" '
            f'aria-selected="{selected}" aria-controls="{panel_id}" '
            f'tabindex="{tabindex}" data-lang="{lang_id}" '
            f'data-source="{base}/{filename}" data-file="{filename}">'
            f'{language}</button>'
        )
        panels.append(
            f'<div role="tabpanel" id="{panel_id}" aria-labelledby="{tab_id}" tabindex="0"{hidden}>'
            f'<pre><code class="language-{prism_lang}">{escape(source)}</code></pre></div>'
        )
    first_src = f"{base}/{files[0][2]}"
    label = escape(SUITES[name][0])
    return (
        f'<div class="code-example" id="{name}-examples">'
        f'<div class="code-tabs" data-code-tabs>'
        f'<div class="code-tabs-bar">'
        f'<div class="code-tab-list" role="tablist" aria-label="{label} example language">'
        f'{"".join(tabs)}</div>'
        f'<div class="code-tabs-actions">'
        f'<button type="button" class="code-tab-btn" data-copy>Copy</button>'
        f'<a class="code-tab-link" data-source-link href="{first_src}">Source ↗</a>'
        f'</div></div>'
        f'<div class="code-tab-panels">{"".join(panels)}</div>'
        f'</div>'
        f'<p class="code-example-note">Run from <a href="{base}">{directory}</a> in the SDK checkout. '
        f'Java imports the functions in <a href="{base}/java.bindings">java.bindings</a>.</p>'
        f'</div>'
    )


SPREADSHEET_FORMATS = ('gnumeric', 'ods', 'xlsx')


# One saved native run backs four independently filterable standards.
COMPRESSION = {
    'deflate': ('DEFLATE', 'DEFLATE', 'RFC 1951'),
    'zlib': ('ZLIB', 'zlib', 'RFC 1950'),
    'gzip': ('GZIP', 'gzip', 'RFC 1952'),
    'lz4': ('LZ4 block format', 'LZ4 blocks', 'LZ4 1.10.0'),
}

GROUPS = {
    'text': ('Text', ('re', 'marked', 'commonmark', 'gfm', *site_network_text.GROUPS['text'])),
    'documents': ('Documents', DOCUMENT_FORMATS),
    'numbers': ('Numbers & math', ('numpy', 'random', *site_numerics.INFO)),
    'time': ('Dates & time', ('datetime', *site_dates.INFO)),
    'formats': ('Data formats', ('json', 'xml', 'yaml', 'csv', 'tsv', 'struct', *SPREADSHEET_FORMATS)),
    'compression': ('Compression', tuple(COMPRESSION)),
    'networking': ('Networking', ('requests', 'ip', 'tcpip', *site_network_text.GROUPS['networking'])),
    'databases': ('Databases', tuple(site_databases.TAGS)),
    'storage': ('Storage & data', ('pathlib', 'collections', 'itertools')),
    'ui': ('UI', tuple(json.loads((ROOT / 'tests/coverage/ui.json').read_text()))),
    'gpu': ('GPU', tuple(evidence_ui.GPU_APIS)),
    'languages': ('Languages', ('c', 'javascript', 'typescript', 'python', 'java', 'go', 'kotlin', 'lua', 'pascalscript')),
    'assembly': ('Assembly', site_assembly.KEYS),
    'system': ('System & platforms', ('argparse', 'android', 'android-ndk', 'linux', 'windows')),
}
ui_cards = GROUPS['ui'][1]
if len(set(ui_cards)) != len(ui_cards) or set(ui_cards) != validation.UI_REPORTS | {'react-dom'}:
    raise ValueError('UI categories and measured reports disagree')
REPORTS = {name: SUITES[name][0] for group, (_, names) in GROUPS.items()
           for name in ((group,) if group == 'compression' else names) if name in SUITES}
if REPORTS.keys() | {'go-stdlib'} != SUITES.keys():
    raise ValueError('Each coverage suite needs a group')
REPORTS.update(android='Android', linux='Linux', behavior='Behavior checks', conformance='Conformance', method='Measurement details')

# The upstream project, language or specification each entry is measured
# against. Shown as the entry's reference tag and offered as a filter.
REFERENCE_TAGS = {
    'tcpip': 'IETF', 'ip': 'IETF', 'json': 'RFC 8259', 'xml': 'XML 1.0', 'c': 'C99', 'javascript': 'Test262',
    'typescript': 'TypeScript', 'python': 'CPython', 'java': 'Java SE', 'go': 'Go', 'go-stdlib': 'Go', 'kotlin': 'Kotlin 2.2', 'pascalscript': 'RemObjects',
    'lua': 'Lua', 'libgdx': 'libGDX', 'raygui': 'raygui', 'direct2d': 'Direct2D',
    'raylib': 'raylib', 'love': 'LÖVE', 'xterm': 'xterm.js', 'marked': 'Marked',
    'three': 'three.js', 'html': 'HTML', 'css': 'CSS', 'react': 'React',
    'react-native': 'React Native', 'react-dom': 'React DOM', 'mui': 'MUI', 'x-charts': 'MUI X', 'cui': 'CUI',
    're': 'Python', 'pathlib': 'Python', 'collections': 'Python', 'datetime': 'Python',
    'struct': 'Python', 'random': 'Python', 'requests': 'Python', 'numpy': 'NumPy',
    'itertools': 'Python', 'argparse': 'Python', 'tkinter': 'Tcl/Tk',
    'compression': 'RFC 1951 · 1950 · 1952 · LZ4',
    'commonmark': 'CommonMark', 'gfm': 'GFM', 'yaml': 'PyYAML', 'csv': 'RFC 4180', 'tsv': 'IANA TSV',
    'txt': 'RFC 3629', 'pdf': 'PDF', 'docx': 'ECMA-376', 'pptx': 'ECMA-376',
    'odt': 'ODF', 'odp': 'ODF',
    'gnumeric': 'Gnumeric', 'ods': 'ODF', 'xlsx': 'ECMA-376',
    'android': 'Android', 'android-ndk': 'Android NDK', 'linux': 'Linux', 'windows': 'Windows',
}


REFERENCE_TAGS.update(dict.fromkeys(evidence_ui.GPU_APIS, 'DOM'))
REFERENCE_TAGS.update(site_databases.TAGS)
REFERENCE_TAGS[site_assembly.EXECUTION] = 'GNU as'
REFERENCE_TAGS.update(dict.fromkeys(site_assembly.MODES, 'iced-x86 1.21.0'))
REFERENCE_TAGS.update({key: value[2] for key, value in COMPRESSION.items()})
REFERENCE_TAGS.update({key: value[1] for key, value in site_network_text.INFO.items()})
REFERENCE_TAGS.update({key: value[1] for key, value in site_numerics.INFO.items()})
REFERENCE_TAGS.update({key: value[1] for key, value in site_dates.INFO.items()})


def reference_tag_anchor(name, href, version):
    tag = REFERENCE_TAGS[name]
    title = f'reference: {tag} · {version}'
    return (f'<a class="card-tag" href="{escape(href)}" title="{escape(title)}" '
            f'aria-label="{escape(title)}"><span class="tag-prefix">reference:</span> '
            f'{escape(tag)}<span class="tag-arrow" aria-hidden="true">↗</span></a>')


C_CLIENT_EXAMPLES = {
    'sqlite-c': 'https://git.waozi.xyz/ziran/sqlite/src/branch/master/tests/statement.c',
    'database-calls': 'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/databases/example.c',
}

CORE_EXAMPLES = {
    **dict.fromkeys(site_assembly.MODES, '/core/asm'),
    **{name: f'https://git.waozi.xyz/ziran/ziran/src/branch/master/examples/module-libraries/entries/{module}_{module}'
       for name, module in [('sqlite', 'sqlite'), ('sqlite-extensions', 'sqlite'), ('postgresql', 'libpq'), ('mysql', 'mysql'),
                            ('mariadb', 'mysql'), ('duckdb', 'duckdb')]},
    'txt': '/core/text',
    'tcpip': '/core/tcpip', 'ip': '/core/ip',
    'json': '/core/json',
    'compression': '/core/zip',
    'yaml': 'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/python/programs/import_yaml.py',
    'csv': '/core/csv',
    'tsv': '/core/csv',
    'commonmark': '/core/text',
    'gfm': '/core/text',
    'gnumeric': '/core?consumer=gnumeric',
    'ods': '/core?consumer=gnumeric',
    'xlsx': '/core?consumer=gnumeric',
}


def examples_link(name):
    """Runnable six-language examples: the core catalog first, then the
    live galleries, then the multi-language SDK examples."""
    if name in C_CLIENT_EXAMPLES:
        return C_CLIENT_EXAMPLES[name]
    if name in CORE_EXAMPLES:
        return CORE_EXAMPLES[name]
    consumers = [pkg for pkg, suite in site_core_links.REPORTS.items() if suite == name]
    if consumers:
        primary = name if name in consumers else consumers[0]
        return f'/core?consumer={primary}'
    if name in FRAMEWORKS:
        return FRAMEWORKS[name][1]
    if name in PY_LIB_SUITES:
        return (f'https://git.waozi.xyz/ziran/ziran/src/branch/master/'
                f'examples/python-libs/entries/{name}')
    return None


def write_page(name, title, description, content, snapshot=None, catalog_head=''):
    path = '/coverage' + (f'/{name}' if name else '')
    if name:
        navigation = ['<a href="/coverage">Overview</a>']
        for slug, label in REPORTS.items():
            current = ' aria-current="page"' if slug == name else ''
            navigation.append(f'<a href="/coverage/{slug}"{current}>{label}</a>')
        navigation_html = ('<nav class="section-nav" aria-label="Coverage reports">'
                           + '\n'.join(navigation) + '</nav>')
    else:
        navigation_html = ''
    data = ''
    if snapshot:
        if name in snapshot:
            snapshot = {**snapshot, name: coverage_shards.publish(name, snapshot[name])}
        # Fixture strings must never close the JSON script tag.
        serialized = json.dumps(snapshot, indent=2, ensure_ascii=False).replace('<', '\\u003c')
        data = f'<script type="application/json" id="snapshot-data">\n{serialized}\n</script>'
    template = Template(Path(__file__).with_name('coverage.html').read_text())
    html = template.substitute(
        path=path, title=escape(title), description=escape(description),
        header=site_header(path), assets='../assets' if name else 'assets',
        navigation_html=navigation_html, catalog_head=catalog_head,
        content=content, snapshot=data)
    page = SITE / (path[1:] + '.html')
    page.parent.mkdir(exist_ok=True)
    from site_assets import version_urls
    page.write_text(version_urls(page, html))


def read_snapshot(name):
    page = SITE / 'coverage' / f'{name}.html'
    data = page.read_text().split('<script type="application/json" id="snapshot-data">', 1)[1]
    snapshot = json.loads(data.split('</script>', 1)[0], object_hook=original_input)
    if name in snapshot:
        coverage_shards.restore_measurement(snapshot, name)
    return snapshot


def go_inventory(grammar):
    packages = read_snapshot('go-stdlib')
    return coverage_go.combine(grammar, packages['go-stdlib']), packages


def write_suite(name, suite, measured):
    label = SUITES[name][0]
    display = suite
    packages = None
    if name == 'go':
        display, packages = go_inventory(suite)
    content = section(name, display, measured, grammar=suite, packages=packages)
    if 'inputs' in measured:
        measured = dict(measured, inputs=published_inputs(measured['inputs']))
    if suite.get('measurement'):
        capture = suite['measurement']['capture']
        published = dict(capture, inputs=published_inputs(capture['inputs']))
        suite = dict(suite, measurement=dict(suite['measurement'], capture=published))
    snapshot = {name: suite}
    if name == 'go':
        snapshot = {'raw_suite': coverage_shards.publish('go-grammar', suite), 'go': display}
    snapshot.update(measurements={name: measured}, groups=evidence_ui.groups(name, display, measured))
    write_page(name, f'{label} coverage',
               f'Ziran {label} test results, searchable inventory, case evidence and pinned sources.',
               content, snapshot)


def saved_cards():
    text = (SITE / 'coverage.html').read_text()
    cards = re.findall(r'(<article\s+id="([\w-]+)-card"[^>]*class="standard-card catalog-card".*?</article>)',
                       text, re.S)
    catalog = {name: card for card, name in cards}
    if len(cards) != len(catalog):
        raise ValueError('Duplicate coverage card')
    return catalog


def saved_catalog(names=GROUPS['languages'][1]):
    """Refresh only cards backed by the selected measurements."""
    catalog = saved_cards()
    for name in dict.fromkeys('go' if n == 'go-stdlib' else n for n in names):
        snapshot = read_snapshot(name)
        suite = snapshot[name]
        if name == 'javascript':
            catalog.update(gpu_cards(suite))
        if name == 'compression':
            catalog.update(compression_cards(suite))
            continue
        catalog[name] = catalog_suite_card(name, suite, snapshot['measurements'][name])
        if name == 'react':
            update_export_cards(catalog, suite)
    return catalog


def update_export_cards(catalog, react):
    # React DOM's exports are checked by name in the React behavior suite.
    for key, label, report in site_compatibility.export_reports():
        catalog[key] = catalog_export_card(key, label, report, react)


def refresh_catalog(names):
    if 'go-stdlib' in names and 'go' not in names:
        grammar = read_snapshot('go')
        write_suite('go', grammar['go'], grammar['measurements']['go'])
        names = [*names, 'go']
    format_catalog(saved_catalog(names), names)


def format_catalog(catalog, names):
    write_catalog(catalog)
    pages = [SITE / 'coverage' / f'{name}.html' for name in names]
    subprocess.run([ROOT / 'node_modules/.bin/prettier', '--write', SITE / 'coverage.html', *pages], check=True)


def catalog_groups(catalog):
    # A partial refresh preserves the JavaScript report and its drilldowns together.
    if catalog.keys().isdisjoint(evidence_ui.GPU_APIS):
        return {key: group for key, group in GROUPS.items() if key != 'gpu'}
    return GROUPS


def write_catalog(catalog):
    order = [key for _, names in catalog_groups(catalog).values() for key in names]
    if set(order) != catalog.keys() or len(order) != len(catalog):
        raise ValueError('Each compatibility card needs one category')
    write_page('', 'Compatibility coverage',
               'Capabilities grouped by function, with results per upstream reference '
               'and runnable examples in six languages.',
               catalog_page(catalog), catalog_head=CATALOG_STYLES)


def expand_for_render(suite, measured, previous, catalog):
    """Keep a retired inventory and its score together until it is measured again."""
    try:
        validation.expand_inventory(suite)
    except validation.RetiredInventoryEntries as error:
        if not site_evidence.keep_stale:
            raise
        name = suite['name']
        keys = COMPRESSION if name == 'compression' else ('go' if name == 'go-stdlib' else name,)
        if name == 'javascript':
            keys = (name, *previous.keys().intersection(evidence_ui.GPU_APIS))
        catalog.update({key: previous[key] for key in keys})
        site_evidence.note(SITE / 'coverage' / f'{name}.html', measured['generated_at'][:10],
                           'The API inventory changed after this measurement.')
        print(f'Kept the committed {name} report: {error}')
        return False
    return True


def render_platform(catalog, key, label, total, scope, reference):
    platform_card = partial(scorecard, reference=card_reference(label, *reference))
    tag_anchor = reference_tag_anchor(key, reference[1], f'{label} {reference[0]}')
    blob = ' '.join((key, label, GROUPS['system'][0], REFERENCE_TAGS[key], scope))

    if key not in ('android', 'linux'):
        catalog[key] = site_compatibility.native_report(
            key, label, total, scope, card=catalog_card, tag=tag_anchor,
            scorecard=platform_card, page=write_page)
        return

    if key == 'android':
        report = site_android.combined_report()
        site_android.publish(report)
        description = 'Android SDK and source comparisons across ZX, portable and native execution.'
        content = site_android.content(report, platform_card, explorer)
        digest = hashlib.sha256(site_android.REPORT.read_bytes()).hexdigest()[:12]
        data = {'android_report': f'/assets/android-coverage.json?v={digest}'}
    else:
        report = site_linux.read_report()
        suite = site_linux.suite(report)
        description = 'Measured Linux syscall behavior through C99 and ZX.'
        content = site_linux.content(report, platform_card, explorer)
        data = {'linux': suite, 'measurements': {'linux': {}}, 'groups': evidence_ui.groups('linux', suite, {})}

    counts = (report['verified'], report['failed'], report['untested'])
    url = f'/coverage/{key}'
    catalog[key] = catalog_card(key, label, counts, tag_anchor=tag_anchor,
                                category=GROUPS['system'][0], scope=scope, url=url, blob=blob,
                                link=lambda state, text: f'<a href="{url}?state={state}#{key}-features">{text}</a>')
    write_page(key, f'{label} API coverage', description, content, data)


def render(refresh_all=True, *, seed_history=False, inventories_only=False):
    evidence_ui.profiles.cache_clear()
    evidence_ui.samples.cache_clear()
    profiles = evidence_ui.profiles()
    for reports, mapping in ((profiles, evidence_ui.RELATED), (evidence_ui.samples(), evidence_ui.SAMPLES)):
        assigned = {key for keys in mapping.values() for key in keys}
        if assigned != reports.keys() or not mapping.keys() <= SUITES.keys() | {'sdk'}:
            raise ValueError(f'Check coverage card assignments for {assigned ^ reports.keys()}')
    catalog = {}
    previous = saved_cards() if site_evidence.keep_stale else {}
    kept = {}

    def section(keys, build):
        """Publish one report. The website build keeps its committed page if it is rejected."""
        try:
            build()
        except ValueError as error:
            if not site_evidence.keep_stale:
                raise
            for key in keys:
                catalog[key] = previous[key]
                kept[key] = str(error)

    # Render Go after the package report so both use its latest saved rows.
    packages_changed = False
    for name in sorted(SUITES, key=lambda key: key == 'go'):
        if not (SITE / 'coverage' / f'{name}.html').is_file():
            continue
        data = read_snapshot(name)
        suite, measured = data[name], data['measurements'][name]
        if seed_history and 'comparison' not in measured:
            evidence_ui.previous_run(name, suite, measured, git)
        saved_count = len(suite['features'])
        if not inventories_only and not expand_for_render(suite, measured, previous, catalog):
            continue
        if name == 'javascript':
            catalog.update(gpu_cards(suite))
        if name == 'compression':
            catalog.update(compression_cards(suite))
        elif name != 'go-stdlib':
            catalog[name] = catalog_suite_card(name, suite, measured)
        if name == 'go-stdlib':
            packages_changed = len(suite['features']) != saved_count
        if refresh_all or len(suite['features']) != saved_count or (name == 'go' and packages_changed):
            write_suite(name, suite, measured)
    for platform in site_compatibility.platform_inventories():
        section([platform[0]], partial(render_platform, catalog, *platform))
    if inventories_only:
        return
    section([], lambda: update_export_cards(catalog, read_snapshot('react')['react']))
    section(list(site_databases.TAGS), partial(site_databases.refresh, sys.modules[__name__], catalog))
    section(site_assembly.KEYS, partial(site_assembly.refresh, sys.modules[__name__], catalog))
    for module in (site_network_text, site_numerics, site_dates):
        section(list(module.INFO), partial(module.publish, catalog, catalog_card, reference_tag_anchor,
                                           write_page, coverage_ring))
    if site_evidence.keep_stale:
        for key in previous.keys() - catalog.keys():
            catalog[key] = previous[key]
            kept[key] = 'No new result for this report'
    write_catalog(catalog)
    date_kept_pages(kept)
    if refresh_all:
        section([], partial(site_behavior.render, profiles, write_page))
        def conformance():
            import site_conformance
            saved = (SITE / 'assets/conformance.json').read_bytes()
            report = json.loads(saved)
            content = site_conformance.render(report, site_conformance.validate(report), hashlib.sha256(saved).hexdigest()[:12])
            write_page('conformance', 'Independent conformance tests',
                       'Explore Ziran results for upstream tests, randomized programs and feature interactions.', content)

        section([], conformance)
        write_page('method', 'Measurement details',
                   'How to read and reproduce Ziran coverage measurements and verify source hashes.',
                   Path(__file__).with_name('coverage_method.html').read_text())
        sitemap = SITE / 'sitemap.xml'
        text = re.sub(r'  <url><loc>https://ziran.run/coverage/[^<]+</loc></url>\n', '', sitemap.read_text())
        marker = '  <url><loc>https://ziran.run/coverage</loc></url>\n'
        entries = ''.join(f'  <url><loc>https://ziran.run/coverage/{name}</loc></url>\n'
                          for name in sorted(REPORTS.keys() | site_network_text.INFO.keys() |
                                             site_numerics.INFO.keys() | site_dates.INFO.keys() | set(site_assembly.KEYS) | site_databases.TAGS.keys() |
                                             {'android-ndk', 'windows', 'go-stdlib'}))
        text = text.replace(marker, marker + entries)
        text = re.sub(r'  <url><loc>https://ziran.run/examples/[^<]+</loc></url>\n', '', text)
        marker = '  <url><loc>https://ziran.run/examples</loc></url>\n'
        entries = ''.join(f'  <url><loc>https://ziran.run/examples/{name}</loc></url>\n' for name in DEMOS)
        sitemap.write_text(text.replace(marker, marker + entries))


def date_kept_pages(kept):
    """Date every page whose numbers are older than the current sources."""
    reports = {'tests/coverage/databases/sqlite/results.json': ['sqlite'],
               'tests/coverage/databases/sqlite/extensions.json': ['sqlite-extensions'],
               'site/assets/numerics.json': site_numerics.INFO,
               'tests/coverage/dates/results.json': site_dates.TOTALS,
               'tests/benchmarks/coverage/windows.json': ['windows']}
    for report, message in site_evidence.stale.items():
        print(f'Kept {report}: {message}')
        day = site_evidence.verified_day(report)
        for key in reports[report]:
            site_evidence.note(SITE / 'coverage' / f'{key}.html', day)
    for key, message in kept.items():
        page = SITE / 'coverage' / f'{key}.html'
        print(f'Kept the committed {key} card and page: {message}')
        if not page.is_file():
            continue
        day = git('log', '-1', '--format=%cs', '--', str(page.relative_to(ROOT)))
        site_evidence.note(page, day, 'A newer report could not be verified.')


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode().strip()


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def javascript_inputs():
    # Query the compiler's existing dependency target and preprocess the exact
    # runner and its dynamically loaded HTML provider with their production flags.
    runner_rule = ("coverage-javascript-inputs:\n"
                   "\t@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) "
                   "$(shell pkg-config --cflags libxml-2.0) -MM -MT coverage-javascript "
                   "-DZX_DIRECT_CLIB modules/host/clib.c $(ZX_RUN_SRCS) $(ZX_POSIX_HOST)\n"
                   "\t@$(CC) -std=gnu11 -O2 -Isrc $(ZX_RUN_FLAGS) -pthread -fPIC -shared "
                   "$(shell pkg-config --cflags libxml-2.0) -MM -MG -MT coverage-javascript-html "
                   "$(ZX_HTML_SRCS) src/ui/html/css_host.c $(ZX_DOM_CSS)\n"
                   "\t@$(CC) $(COMPILER_FLAGS) -MM -MT coverage-javascript-native "
                   "$(ZX_CORE) src/zx/execute.c src/zx/compiled.c src/zx/compiled_main.c $(ZX_POSIX_HOST)\n")
    paths = set()
    for args in (["make", "-s", "ziran-compiler-inputs"],
                 ["make", "-s", "--eval=" + runner_rule, "coverage-javascript-inputs"]):
        text = subprocess.check_output(args, cwd=ROOT, text=True)
        for rule in text.replace("\\\n", " ").splitlines():
            paths.update(shlex.split(rule.split(":", 1)[1]))
    # The build makes this header of the page engine from JavaScript.
    paths.remove("web-library.inc")
    paths.update(str(path.relative_to(ROOT)) for path in (ROOT / "src/ui/html/library").glob("*.js"))
    paths.add("tools/web-library.py")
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
    return {os.path.normpath(path) for path in paths}


def compiler_sources(name):
    # Use the same preprocessor inputs as the package publisher. The compiler
    # also opens the selected language's SDK files at program compile time.
    rules = subprocess.check_output(["make", "-s", "--no-print-directory", "ziran-compiler-inputs"],
                                    cwd=ROOT, text=True)
    paths = set()
    for rule in rules.replace("\\\n", " ").splitlines():
        target, separator, sources = rule.partition(":")
        if not separator or target != "ziran-compile":
            raise ValueError(f"Invalid compiler dependency: {rule}")
        paths.update(os.path.normpath(file) for file in shlex.split(sources))
    # The portable Go compiler links the SDK HTML parser. Follow the actual
    # includes, including the shared text implementation, without pulling in
    # the separate DOM provider, host Go compiler or unrelated test programs.
    if name in {'go', 'go-stdlib'}:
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
        paths.update({"src/compiler/frontends/java/archives.c", "src/compiler/frontends/java/numeric.c",
                      "src/compiler/shared/jvm/calendar.c"})
    return paths


def python_library_sources(compiler):
    # Imports resolve to packages, so freeze whole packages: those the compiler
    # names itself and everything their manifests depend on. The compiler reads
    # the same manifests, so there is no separate import list to maintain.
    modules = ROOT / "modules"
    named = set()
    for path in compiler:
        file = ROOT / path
        if file.suffix in {".c", ".h"}:
            text = file.read_text()
            named.update(re.findall(r'"([\w-]+)/[\w./-]+"', text))
            # SDK headers also include module headers by relative path.
            named.update(re.findall(r'#include\s+"(?:\.\./)+modules/([\w-]+)/', text))
    pending = [name for name in named if (modules / name / "zx-package.json").is_file()]
    if "python" not in pending:
        raise ValueError("The compiler sources name no Python library package")
    yield from package_sources(pending)


def package_sources(packages):
    modules = ROOT / "modules"
    pending = list(packages)
    seen = set()
    while pending:
        package = pending.pop()
        if package in seen:
            continue
        seen.add(package)
        manifest = json.loads((modules / package / "zx-package.json").read_text())
        pending.extend(name.removeprefix("ziran/") for name in manifest.get("dependencies", ())
                       if name.startswith("ziran/"))
        files = subprocess.check_output(["git", "-C", str(modules / package), "ls-files"], text=True)
        yield from (f"modules/{package}/{file}" for file in files.splitlines()
                    if not file.endswith(".md") and "tests" not in Path(file).parts)


def directory_inputs(root, directory):
    excluded = {'.git', '.kanban', 'build', 'node_modules', '__pycache__'}
    for path in (root / directory).rglob('*'):
        relative = path.relative_to(root)
        if excluded.isdisjoint(relative.parts) and path.is_file():
            yield str(relative)


def capture(name):
    paths = {"Makefile", "package.json", "package-lock.json", "ziran",
             "tests/coverage/run.ts", "tests/coverage/compiler.ts", "tests/coverage/scoring.ts",
             "tests/coverage/inventory.schema.json", "tests/coverage/README.md",
             "scripts/site_coverage.py", "modules/crypto/sha256.h"}
    directories = [f"tests/coverage/{name}"]
    compiler = (compiler_sources(name) if name in {"c", "java", "python", "typescript", "go", "go-stdlib"}
                or name in PY_LIB_SUITES else None)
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
        paths.update({"modules/time/gregorian.h", "tools/web/reader.mjs", "tools/web/reader.flags"})
        # The Java archive helper includes both codec implementations directly.
        paths.update("modules/zip/" + source for source in (
            "archive.h", "codecs.c", "codecs.h", "deflate.c", "deflate.h"))
        # Java reads module bindings and lazily links value helpers. Larger SDK
        # probes also pull in operators and the RegExp implementation.
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules").glob("*/java.bindings"))
        paths.update("modules/javascript/" + source for source in (
            "zx-package.json", "parents.c", "string-number.c", "operands.c", "operators.c",
            "regexp.c", "regexp-pattern.c"))
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules/javascript").glob("*.h"))
        paths.update("modules/math/" + header for header in (
            "bigint.h", "decimal.h", "digits.h", "ziran_bessel.h"))
    if name == "python":
        paths.update({"modules/csv/csv.c", "tools/runner/sources.py", "tools/runner/register.c", "tools/native-env"})
        # Programs that need the C executor on the web run as a built page.
        directories.extend(["tools/web", "modules/pcre2/ziran", "modules/pcre2/src"])
        paths.update({"tests/zx-image/web_browser.mjs", "tests/coverage/web-engine.ts",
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
        paths.update(python_library_sources(compiler))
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
    if name == "c":
        paths.update({"tests/coverage/python/providers.c", "tools/native-env",
                      "tools/runner/register.c", "tools/runner/sources.py"})
        for module in ("process", "host", "time"):
            paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "modules" / module).iterdir()
                         if p.suffix in {".c", ".h"} or p.name == "native.json")
    if name == "html":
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
        if name == "react-native":
            directories.append("src/platform/x11")
            paths.add("tests/coverage/compatibility/exports.json")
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
        paths.update({"examples/gdx/Catch.java", "tools/compiler-cache.py",
                      "tests/coverage/portable.ts", "tools/native-env"})
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/compiler", "src/zx", "src/ui/html", "src/platform/posix",
                        "src/platform/web", "tools/web", "modules/bytes",
                        "modules/math", "modules/ui", "modules/gdx", "modules/host"]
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
        paths.update(javascript_inputs())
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
    if name in {'go', 'go-stdlib'}:
        directories.remove('src/ui/html')  # compiler_sources includes the linked parser
    for directory in directories:
        if compiler is None or directory != "src/compiler":
            paths.update(directory_inputs(ROOT, directory))
    if compiler is not None:
        paths = {p for p in paths if not p.startswith("src/compiler/")} | compiler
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
    return capture_inputs(name, paths)


def capture_inputs(name, paths):
    commit = git("rev-parse", "HEAD")
    compiler = {}
    origins = {}
    if any(path.startswith("src/compiler/") for path in paths):
        compiler = validation.pinned_files("src/compiler", git("rev-parse", commit + ":src/compiler"))
    modified = set(git("diff", commit, "--name-only").splitlines())
    tracked = set(git("ls-files").splitlines())
    inputs = []
    modules = {}
    for p in sorted(paths):
        if p.startswith("src/compiler/"):
            file = ROOT / p
            data = file.read_bytes()
            item = dict(path=p, sha256=hashlib.sha256(data).hexdigest(), modified=True, tracked=p in compiler)
            if p in compiler:
                repo, pin, relative, mode, oid = compiler[p]
                # Compare the same bytes we captured, even if a checkout moved past its pin.
                blob = hashlib.sha1(f"blob {len(data)}\0".encode(), usedforsecurity=False)
                blob.update(data)
                live_mode = "100755" if file.stat().st_mode & 0o100 else "100644"
                if not file.is_symlink() and mode == live_mode and blob.hexdigest() == oid:
                    if repo not in origins:
                        origins[repo] = git("-C", repo, "remote", "get-url", "origin").removesuffix(".git")
                    origin = origins[repo]
                    if not origin.startswith("https://git.waozi.xyz/"):
                        raise ValueError(f"Unexpected compiler origin: {origin}")
                    item.update(modified=False, source_url=f"{origin}/src/commit/{pin}/{relative}")
            inputs.append(item)
            continue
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
    return {"suite": name, "commit": commit, "inputs": inputs}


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
    kinds = {'Syntax errors': 'syntax', 'Module resolution errors': 'module resolution'}
    diagnostics = {f['id']: kinds[f['category']] for f in suite['features'] if f['category'] in kinds}
    selected = [r for r in suite['results'] if r['id'] in diagnostics]
    total = suite['sampling']['selected'] - len(selected)
    text = f'{passed:,} / {total:,} selected runtime files completed on all three Ziran backends'
    notes = [f'ZX, native and portable web each completed {checks:,} assertions across {passed - zero:,} files.']
    for kind in kinds.values():
        rows = [r for r in selected if diagnostics[r['id']] == kind]
        if rows:
            rejected = sum(r['status'] == 'pass' for r in rows)
            notes.append(f'The compiler and reference agreed on {rejected:,} of {len(rows):,} separate {kind} rejection checks.')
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
    'x-charts': 'https://mui.com/x/api/charts/',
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


def suite_reference_target(name, suite):
    """Pinned upstream (url, version) behind a suite's reference."""
    version = suite['inventory_version']
    if name in PY_LIB_SUITES:
        return python_references(name, suite)[name], version
    if name in API_DOCS:
        return API_DOCS[name].format(version=version), version
    if name == 'python':
        series = '.'.join(version.split()[-1].split('.')[:2])
        return f'https://docs.python.org/{series}/reference/', version
    if name == 'javascript':
        return 'https://tc39.es/ecma262/', f'Test262 {version[:12]}'
    if name == 'css':
        return 'https://www.w3.org/TR/css/', f'Webref {version}'
    version, url = inventory_reference(name, suite)
    return url, version


def suite_reference(name, suite):
    label = SUITES[name][0]
    if name in PY_LIB_SUITES:
        url, version = suite_reference_target(name, suite)
        display = f'{label} API' if version.startswith('CPython ') else f'API · {version}'
        return card_reference(label, 'inventory ' + version.removeprefix('CPython '), url, display=display)
    if name in API_DOCS:
        url, version = suite_reference_target(name, suite)
        display = 'API · ' + version.split(' / ')[0]
        if name in {'direct2d', 'cui'}:
            display = 'API reference'
        return card_reference(label, 'inventory ' + version, url, display=display)
    if name == 'python':
        url, version = suite_reference_target(name, suite)
        series = '.'.join(version.split()[-1].split('.')[:2])
        return card_reference(label, 'inventory ' + version, url, display=f'Python {series}')
    if name == 'javascript':
        url, version = suite_reference_target(name, suite)
        return card_reference(label, 'inventory ' + version, url, display='ECMA-262')
    if name == 'css':
        url, version = suite_reference_target(name, suite)
        return card_reference(label, 'inventory ' + version, url, display='W3C CSS')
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


def card(name, suite, *, detail=False, heading=2):
    label = SUITES[name][0]
    counts = catalog_counts(name, suite)
    scope = {'c': 'TC3 · Clauses 5–7', 'python': 'Syntax & APIs', 'javascript': 'Test262 and APIs'}
    if name in SPREADSHEET_FORMATS:
        scope[name] = 'Schema and file checks'
    return scorecard(name, 'Inventory' if detail else label, counts,
                     reference=suite_reference(name, suite),
                     url=None if detail else f'/coverage/{name}', heading=heading,
                     scope='' if detail else scope.get(name, SUITES[name][1] if name in {'compression', 'commonmark', 'gfm', 'csv', 'tsv', 'yaml', 'marked'} else ''),
                     link=lambda state, text: evidence_ui.link(name, text, state=state))


CATALOG_STYLES = '''<style>
.catalog-hero,
.catalog-bar,
#catalog {
  font-family: Manrope, system-ui, sans-serif;
}
.catalog-hero {
  display: grid;
  grid-template-columns: minmax(0, 1.4fr) minmax(250px, 1fr);
  gap: 1.6rem;
  align-items: center;
  padding: 1.5rem 0 1.7rem;
  border-bottom: 1px solid var(--line);
  margin-bottom: 0.9rem;
}
.catalog-hero h1 {
  margin: 0.4rem 0 0.45rem;
}
.catalog-lead {
  color: var(--muted);
  font-size: 1.02rem;
  line-height: 1.5;
  max-width: 54ch;
  margin: 0;
}
.catalog-panel {
  background: var(--panel);
  border: 1px solid var(--line);
  border-radius: 16px;
  padding: 1.05rem 1.2rem;
  display: grid;
  gap: 0.95rem;
  box-shadow: 0 8px 28px -18px color-mix(in srgb, var(--text) 16%, transparent);
}
.catalog-stats {
  display: grid;
  grid-template-columns: repeat(3, minmax(0, 1fr));
  gap: 0.7rem;
}
.catalog-stats strong {
  display: block;
  font-size: 1.6rem;
  font-weight: 800;
  letter-spacing: -0.04em;
  line-height: 1.1;
  color: var(--accent);
  font-variant-numeric: tabular-nums;
}
.catalog-stats span {
  font-size: 0.76rem;
  color: var(--muted);
  font-weight: 600;
}
.catalog-bar {
  position: sticky;
  top: 0;
  z-index: 6;
  margin: 0 -2rem 0.6rem;
  padding: 0.65rem 2rem 0.75rem;
  display: grid;
  gap: 0.55rem;
  background: color-mix(in srgb, var(--bg) 86%, transparent);
  -webkit-backdrop-filter: blur(14px);
  backdrop-filter: blur(14px);
  border-bottom: 1px solid var(--line);
}
.catalog-bar-row {
  display: flex;
  flex-wrap: wrap;
  align-items: center;
  gap: 0.7rem;
}
.catalog-search {
  position: relative;
  flex: 1 1 250px;
  display: flex;
  flex-direction: row;
  align-items: center;
  min-width: 0;
}
.catalog-search input {
  width: 100%;
  min-width: 0;
  padding: 0.6rem 2.4rem 0.6rem 0.9rem;
  border-radius: 10px;
  border: 1px solid var(--line);
  background: var(--panel);
  color: var(--text);
  font-size: 0.93rem;
  font-weight: 500;
}
.catalog-search input:focus {
  outline: none;
  border-color: var(--accent);
  box-shadow: 0 0 0 3px color-mix(in srgb, var(--accent) 18%, transparent);
}
.catalog-search kbd {
  position: absolute;
  right: 0.7rem;
  padding: 0.1rem 0.45rem;
  border-radius: 5px;
  border: 1px solid var(--line);
  background: var(--bg);
  color: var(--muted);
  font:
    600 0.75rem/1.4 system-ui,
    sans-serif;
  pointer-events: none;
}
.catalog-ref-box {
  display: inline-flex;
  flex-direction: row;
  align-items: center;
  gap: 0.45rem;
  color: var(--muted);
  font:
    700 0.85rem/1 system-ui,
    sans-serif;
  max-width: 100%;
}
.catalog-ref-box select {
  min-height: 37px;
  max-width: 100%;
  padding: 0.3rem 0.5rem;
  border-radius: 10px;
  border: 1px solid var(--line);
  background: var(--panel);
  color: var(--text);
  font-size: 0.88rem;
  font-weight: 600;
}
.catalog-count {
  margin-left: auto;
  color: var(--muted);
  font:
    700 0.85rem/1.4 system-ui,
    sans-serif;
  font-variant-numeric: tabular-nums;
}
.category-chips {
  display: flex;
  flex-wrap: wrap;
  gap: 0.4rem;
}
.chip {
  min-height: 34px;
  padding: 0.3rem 0.8rem;
  border-radius: 999px;
  border: 1px solid var(--line);
  background: var(--panel);
  color: var(--muted);
  font-size: 0.82rem;
  font-weight: 700;
  cursor: pointer;
  transition:
    background 120ms,
    color 120ms,
    border-color 120ms;
}
.chip:hover {
  border-color: var(--accent);
  color: var(--accent);
}
.chip.active {
  background: var(--site-soft);
  border-color: var(--accent);
  color: var(--accent);
}
.sr-only {
  position: absolute;
  width: 1px;
  height: 1px;
  padding: 0;
  margin: -1px;
  overflow: hidden;
  clip: rect(0, 0, 0, 0);
  white-space: nowrap;
  border: 0;
}
.catalog-card .card-heading {
  flex-wrap: wrap;
  row-gap: 0.3rem;
}
.card-tag {
  position: relative;
  z-index: 1;
  display: inline-flex;
  align-items: center;
  gap: 0.25rem;
  min-height: 1.65rem;
  padding: 0.1rem 0.58rem;
  border-radius: 999px;
  border: 1px solid var(--line);
  background: var(--site-soft);
  color: var(--muted);
  font:
    650 0.72rem/1.4 Manrope,
    system-ui,
    sans-serif;
  text-decoration: none;
  white-space: nowrap;
  max-width: 100%;
  overflow: hidden;
  text-overflow: ellipsis;
}
.card-tag:hover {
  border-color: var(--accent);
  color: var(--accent);
}
.card-tag .tag-prefix {
  opacity: 0.72;
  font-weight: 500;
}
.card-tag .tag-arrow {
  font-size: 0.78rem;
}
.catalog-group {
  margin-top: 1.7rem;
  scroll-margin-top: 8.5rem;
}
.catalog-anchor {
  display: block;
  height: 0;
  scroll-margin-top: 8.5rem;
}
.catalog-group[hidden] {
  display: none;
}
.catalog-group .coverage-category {
  margin: 0 0 0.8rem;
}
.catalog-grid {
  display: grid;
  grid-template-columns: repeat(auto-fit, minmax(min(100%, 17rem), 1fr));
  gap: 1rem;
}
.catalog-card {
  grid-template-rows: auto minmax(114px, 1fr) auto;
  transition:
    border-color 150ms,
    transform 150ms,
    box-shadow 150ms;
}
.catalog-card .card-heading {
  align-self: start;
}
.catalog-card:hover {
  border-color: color-mix(in srgb, var(--accent) 45%, var(--line));
  transform: translateY(-2px);
  box-shadow: 0 10px 26px -20px color-mix(in srgb, var(--text) 30%, transparent);
}
.catalog-empty {
  padding: 2rem 0 3rem;
  display: grid;
  gap: 0.7rem;
  justify-items: center;
  color: var(--muted);
}
.catalog-empty button {
  min-height: 34px;
  padding: 0.3rem 1rem;
  border-radius: 999px;
  border: 1px solid var(--line);
  background: var(--panel);
  color: var(--accent);
  font-weight: 700;
  cursor: pointer;
}
.catalog-empty button:hover {
  border-color: var(--accent);
}
@media (max-width: 900px) {
  .catalog-hero {
    grid-template-columns: 1fr;
  }
}
@media (max-width: 760px) {
  .catalog-bar {
    margin: 0 -1rem 0.6rem;
    padding: 0.55rem 1rem 0.65rem;
  }
  .category-chips {
    flex-wrap: nowrap;
    overflow-x: auto;
    scrollbar-width: none;
    padding-bottom: 0.15rem;
  }
  .category-chips::-webkit-scrollbar {
    display: none;
  }
  .chip {
    flex: 0 0 auto;
    white-space: nowrap;
  }
}
</style>
'''

CATALOG_SCRIPT = '''<script>
(() => {
  const search = document.querySelector("#catalog-search");
  if (!search) return;
  const select = document.querySelector("#catalog-reference");
  const count = document.querySelector("#catalog-count");
  const empty = document.querySelector("#catalog-empty");
  const resetButton = document.querySelector("#catalog-reset");
  const sections = [...document.querySelectorAll(".catalog-group")];
  const cards = [...document.querySelectorAll(".catalog-card")];
  const chips = [...document.querySelectorAll(".category-chips .chip")];
  let activeCategory = "";

  function applyFilter() {
    const terms = search.value
      .trim()
      .toLowerCase()
      .split(/\\s+/)
      .filter(Boolean);
    const reference = select.value;
    for (const chip of chips) {
      chip.classList.toggle("active", chip.dataset.category === activeCategory);
    }
    let visible = 0;
    for (const card of cards) {
      const matchReference = !reference || card.dataset.tags === reference;
      const matchCategory = !activeCategory || card.dataset.category === activeCategory;
      const blob = card.dataset.search || "";
      const matchQuery = terms.every((term) => blob.includes(term));
      card.hidden = !(matchReference && matchCategory && matchQuery);
      if (!card.hidden) {
        visible++;
      }
    }
    for (const section of sections) {
      section.hidden = ![...section.querySelectorAll(".catalog-card")].some(
        (card) => !card.hidden
      );
    }
    count.textContent = visible + (visible === 1 ? " entry" : " entries");
    if (empty) {
      empty.hidden = visible > 0;
    }
  }

  function pushUrl() {
    const url = new URL(location.href);
    if (select.value) {
      url.searchParams.set("reference", select.value);
    } else {
      url.searchParams.delete("reference");
    }
    if (activeCategory) {
      url.searchParams.set("category", activeCategory);
    } else {
      url.searchParams.delete("category");
    }
    if (search.value.trim()) {
      url.searchParams.set("q", search.value.trim());
    } else {
      url.searchParams.delete("q");
    }
    history.replaceState(null, "", url);
  }

  function syncFromUrl() {
    const params = new URL(location.href).searchParams;
    const reference = params.get("reference") || "";
    select.value = reference;
    if (select.selectedIndex < 0) {
      select.selectedIndex = 0;
    }
    const category = params.get("category") || "";
    activeCategory = chips.some((chip) => chip.dataset.category === category) ? category : "";
    const query = params.get("q");
    if (query !== null && search.value !== query) {
      search.value = query;
    }
    applyFilter();
  }

  let shareTimer = 0;
  search.addEventListener("input", () => {
    applyFilter();
    clearTimeout(shareTimer);
    shareTimer = setTimeout(pushUrl, 300);
  });
  select.addEventListener("change", () => {
    pushUrl();
    applyFilter();
  });
  for (const chip of chips) {
    chip.addEventListener("click", () => {
      activeCategory = activeCategory === chip.dataset.category ? "" : chip.dataset.category;
      pushUrl();
      applyFilter();
    });
  }
  if (resetButton) {
    resetButton.addEventListener("click", () => {
      search.value = "";
      select.value = "";
      activeCategory = "";
      pushUrl();
      applyFilter();
    });
  }
  document.addEventListener("keydown", (event) => {
    if (
      event.key === "/" &&
      !event.ctrlKey &&
      !event.altKey &&
      !event.metaKey &&
      !(event.target instanceof Element && event.target.matches("input,textarea,select"))
    ) {
      event.preventDefault();
      search.focus();
    }
  });
  window.addEventListener("popstate", syncFromUrl);
  window.addEventListener("pageshow", syncFromUrl);
  syncFromUrl();
})();
</script>
'''


def catalog_card(name, title, counts, *, tag_anchor, category, scope='', url=None,
                 examples=None, link=None, popover='', blob=''):
    ring = coverage_ring(name, title, counts)
    key = []
    for state, state_title, value in zip(('pass', 'fail', 'untested'),
                                         ('Passed', 'Failing', 'Untested'), counts):
        number = f'{value:,}'
        if link and value:
            number = link(state, number)
        key.append(f'<li><i class="swatch {state}" aria-hidden="true"></i>{state_title}'
                   f'<strong>{number}</strong></li>')
    actions = f'<small>{escape(scope)}</small>' if scope else ''
    details_class = 'card-details' if examples else 'card-link'
    if url:
        actions += (f'<a class="{details_class}" href="{escape(url)}" '
                    f'aria-label="{escape(title)} details">Details</a>')
    elif popover:
        actions += (f'<button id="{name}" class="{details_class}" popovertarget="{name}-names" '
                    f'aria-label="{escape(title)} export details">Details</button>')
    if examples:
        scope_label = 'C99 example' if name in C_CLIENT_EXAMPLES else 'examples in six languages'
        label = 'Example' if name in C_CLIENT_EXAMPLES else 'Examples'
        actions += (f'<a class="card-link" href="{escape(examples)}" '
                    f'title="Runnable {scope_label}" '
                    f'aria-label="{escape(title)} {scope_label}">{label}</a>')
    return (f'<article id="{name}-card" class="standard-card catalog-card" '
            f'data-category="{escape(category)}" '
            f'data-tags="{escape(REFERENCE_TAGS[name])}" '
            f'data-search="{escape(blob.lower())}">\n'
            f'  <div class="card-heading"><h3 id="{name}-card-title">{escape(title)}</h3>'
            f'{tag_anchor}</div>\n  {ring}\n'
            f'  <ul class="chart-key" aria-label="{escape(title)}">{"".join(key)}</ul>\n'
            f'  <div class="card-actions">{actions}</div>{popover}</article>')


def gpu_cards(suite):
    features = suite['features']
    groups = evidence_ui.gpu_groups(features)
    cards = {}
    for key, label in evidence_ui.GPU_APIS.items():
        members = [features[i] for i in groups[key]['indices']]
        statuses = Counter(row['status'] for row in members)
        counts = tuple(statuses[state] for state in ('pass', 'fail', 'untested'))
        if sum(counts) != len(members):
            raise ValueError(f'Unclassified {label} result')
        cards[key] = catalog_card(
            key, label, counts, category='GPU', scope=f'{len(members):,} JavaScript API entries',
            tag_anchor=reference_tag_anchor(key, members[0]['url'], 'TypeScript lib.dom.d.ts'),
            url=f'/coverage/javascript?depth={key}#javascript-features',
            link=lambda state, text, group=key: evidence_ui.link('javascript', text, depth=group, state=state),
            blob=' '.join(('GPU', label, 'JavaScript DOM', *(row['name'] for row in members))))
    return cards


def compression_cards(suite):
    sources = {source['name']: source['url'] for source in suite['sources']}
    features = suite['features']
    if {f['category'] for f in features} != {entry[0] for entry in COMPRESSION.values()}:
        raise ValueError('Each compression standard needs its own card')
    calls = Counter()
    for result in suite['results']:
        calls[result['feature']] += result.get('calls', 0)
    cards = {}
    for key, (category, label, reference) in COMPRESSION.items():
        members = [f for f in features if f['category'] == category]
        statuses = Counter(f['status'] for f in members)
        counts = tuple(statuses[state] for state in ('pass', 'fail', 'untested'))
        if sum(counts) != len(members):
            raise ValueError(f'Unclassified {category} result')
        executions = sum(calls[f['id']] for f in members)
        scope = f'{len(members)} checks · native C99'
        if executions:
            scope += f' · {executions:,} calls'
        query = urlencode({'category': category, 'state': 'all'})
        cards[key] = catalog_card(
            key, label, counts, category='Compression', scope=scope,
            tag_anchor=reference_tag_anchor(key, sources[category], label),
            url=f'/coverage/compression?{query}#compression-features', examples=examples_link('compression'),
            link=lambda state, text, group=category: evidence_ui.link('compression', text, state=state, category=group),
            blob=' '.join(('Compression', category, label, reference, scope, *(f['name'] for f in members))))
    return cards


def lua_references(suite):
    manual = suite['sources'][0]['version']
    interpreter = next(s['version'] for s in suite['sources'] if '/ftp/lua-' in s['url'])
    jit = next(s['version'] for s in suite['sources'] if s['url'] == 'https://luajit.org/extensions.html')
    return f'Lua {manual}', f'Lua {interpreter}', f'LuaJIT {jit}'


def lua_breakdown(suite):
    manual, interpreter, jit = lua_references(suite)
    rows = []
    for extension, label in ((False, f'{manual} manual ({interpreter})'), (True, f'{jit} extensions')):
        states = Counter(f['status'] for f in suite['features'] if (f['category'] == 'LuaJIT') == extension)
        rows.append(f'<strong>{escape(label)}</strong> · {states["pass"]} / {sum(states.values())} passed · '
                    f'{states["fail"]} failing · {states["untested"]} untested')
    return '<p>' + '<br>'.join(rows) + '</p>'


def catalog_suite_card(name, suite, measured=None):
    if name == 'go':
        suite, packages = go_inventory(suite)
    label = SUITES[name][0]
    category = next(key for key, (_, names) in GROUPS.items() if name in names)
    url, version = suite_reference_target(name, suite)
    tag_anchor = reference_tag_anchor(name, url, f'{label} {version}')
    counts = catalog_counts(name, suite)
    scope = version if name == 'datetime' else SUITES[name][1]
    if name == 'lua':
        manual, _, jit = lua_references(suite)
        scope = f'{manual} + {jit}'
    if category == 'languages' and measured is not None:
        if name == 'lua':
            _, interpreter, jit = lua_references(suite)
            scope = f'{interpreter} + {jit}'
        elif name == 'typescript':
            scope = f'TypeScript {version}'
        elif name in {'kotlin', 'pascalscript'}:
            scope = f'{REFERENCE_TAGS[name]} · {version[:12]}'
        else:
            scope = version
        if suite.get('previous_inventory'):
            scope += ' · Inventory only'
        else:
            kind = 'Archived' if measured.get('archived_toolchain') else 'Measured'
            scope += f" · {kind} {measured['generated_at'][:10]}"

    if name == 'go':
        scope = 'Grammar + standard library · ' + scope
        if measured:
            library_date = packages['measurements']['go-stdlib']['generated_at'][:10]
            if library_date != measured['generated_at'][:10]:
                scope += ' / ' + library_date

    def result_link(state, text):
        return evidence_ui.link(name, text, state=state)

    blob = ' '.join((name, label, GROUPS[category][0], REFERENCE_TAGS[name], scope))
    if name == 'go':
        blob += ' go-stdlib go libraries'
    return catalog_card(name, label, counts, tag_anchor=tag_anchor,
                        category=GROUPS[category][0], scope=scope,
                        url=f'/coverage/{name}', examples=examples_link(name),
                        link=result_link, blob=blob)


def catalog_counts(name, suite):
    statuses = Counter(feature['status'] for feature in suite['features'])
    counts = (statuses['pass'], statuses['fail'], statuses['untested'])
    if sum(counts) != suite['summary']['features']:
        raise ValueError(f'Incomplete inventory for {name}')
    return counts


def export_outcomes(name, report, suite):
    """Sort exposed names by the behavior the suite measured for this version."""
    if suite is None:
        return [], [], report['exposed']
    if not any(source['name'].split()[0] == name and source['version'] == report['version']
               for source in suite['sources']):
        raise ValueError(f'{name}: the measured suite does not cover version {report["version"]}')
    statuses = {feature['id']: feature['status'] for feature in suite['features']}
    return tuple([symbol for symbol in report['exposed']
                  if statuses.get(symbol, 'untested') == status]
                 for status in ('pass', 'fail', 'untested'))


def catalog_export_card(name, label, report, suite=None):
    passed, failed, untested = export_outcomes(name, report, suite)
    tag_anchor = reference_tag_anchor(name, API_DOCS[name], f'{label} {report["version"]}')
    lists = []
    for names, state_title in [(report['absent'], 'Failing · missing exports'),
                               (failed, 'Failing · behavior'), (passed, 'Passed · behavior'),
                               (untested, 'Untested · exported'),
                               (report['members'], 'Untested · declarations')]:
        if names:
            items = ''.join(f'<li><code>{escape(symbol)}</code></li>' for symbol in names)
            lists.append(f'<h3>{state_title} · {len(names)}</h3><ul>{items}</ul>')
    pins = []
    for entry in report['entries']:
        source = f"https://cdn.jsdelivr.net/npm/{name}@{entry['version']}/{entry['file']}"
        pins.append(f'<a href="{escape(source)}">{escape(entry["name"])}</a>')
    popup = (f'<div popover id="{name}-names" class="export-names" '
             f'aria-label="{label} exports">\n'
             f'  <button popovertarget="{name}-names" popovertargetaction="hide" '
             f'aria-label="Close">×</button>\n'
             f'  <h2>{label} · {escape(report["version"])}</h2>\n'
             f'  <p>Matching an export name does not verify behavior. Missing exports fail the name check.'
             f'{" Passed entries match upstream results in the React suite." if suite else ""}</p>'
             f'  <p>Inventory sources · {" · ".join(pins)}</p>{"".join(lists)}</div>')
    blob = ' '.join((name, label, 'UI', REFERENCE_TAGS[name], 'Exports'))
    return catalog_card(name, label, (len(passed), report['missing'] + len(failed),
                                      len(untested) + len(report['members'])),
                        tag_anchor=tag_anchor, category='UI', scope='Exports and members' if report['members'] else 'Exports',
                        popover=popup, blob=blob)


def catalog_page(catalog):
    categories = catalog_groups(catalog)
    entries = len(catalog)
    references = sorted({REFERENCE_TAGS[key] for key in catalog})
    reference_options = ''.join(f'<option>{escape(tag)}</option>' for tag in references)
    category_chips = ['<button type="button" class="chip active" data-category="">All</button>']
    for label, _ in categories.values():
        category_chips.append(f'<button type="button" class="chip" '
                              f'data-category="{escape(label)}">{escape(label)}</button>')
    legacy_anchors = {
        'ui': ('frameworks', 'web'),
        'languages': ('frontends',),
        'system': ('platforms',),
        'text': ('document-apis',),
        'numbers': ('science',),
        'storage': ('core',),
    }
    groups = []
    for key, (label, names) in categories.items():
        cards = ''.join(catalog[name] for name in names)
        anchors = ''.join(
            f'<span id="{alias}" class="catalog-anchor" aria-hidden="true"></span>'
            for alias in legacy_anchors.get(key, ())
        )
        groups.append(f'<section class="catalog-group" id="{key}">{anchors}'
                      f'<h2 class="coverage-category">{escape(label)}'
                      f'<span aria-label="{len(names)} entries">{len(names)}</span></h2>'
                      f'<div class="catalog-grid">{cards}</div></section>')
    return (f'<header class="catalog-hero">\n'
            f'  <div>\n    <p class="eyebrow">Ziran SDK</p>\n'
            f'    <h1>Compatibility coverage</h1>\n'
            f'    <p class="catalog-lead">Each language shows its measurement dates. See Details for the tested syntax and APIs. '
            f'Legacy runtimes can pass these checks. Portable frontend and module support '
            f'remains unverified. <a href="/coverage/method">How to read results</a></p>\n  </div>\n'
            f'  <div class="catalog-panel">\n    <div class="catalog-stats">\n'
            f'      <div><strong>{entries}</strong><span>entries</span></div>\n'
            f'      <div><strong>{len(categories)}</strong><span>categories</span></div>\n'
            f'      <div><strong>{len(references)}</strong><span>references</span></div>\n'
            f'    </div>\n  </div>\n</header>\n'
            f'<section class="catalog-bar" aria-label="Filter capabilities">\n'
            f'  <div class="catalog-bar-row">\n'
            f'    <label class="catalog-search">\n'
            f'      <span class="sr-only">Search capabilities</span>\n'
            f'      <input type="search" id="catalog-search" placeholder="Search capabilities…" '
            f'autocomplete="off" />\n      <kbd aria-hidden="true">/</kbd>\n    </label>\n'
            f'    <label class="catalog-ref-box"><span>Reference</span>\n'
            f'      <select id="catalog-reference">\n'
            f'        <option value="">All references</option>{reference_options}\n'
            f'      </select>\n    </label>\n'
            f'    <output id="catalog-count" class="catalog-count" aria-live="polite">{entries} entries</output>\n'
            f'  </div>\n'
            f'  <div class="category-chips" role="group" '
            f'aria-label="Capability category">{"".join(category_chips)}</div>\n'
            f'</section>\n'
            f'<div id="catalog">{"".join(groups)}\n'
            f'  <div class="catalog-empty" id="catalog-empty" hidden>\n'
            f'    <p>No entries match the current filter.</p>\n'
            f'    <button type="button" id="catalog-reset">Reset filters</button>\n'
            f'  </div>\n</div>\n'
            f'<nav class="report-links" aria-label="Detailed results">\n'
            f'  <a id="behavior" href="/coverage/behavior">Behavior</a>\n'
            f'  <a href="/coverage/conformance">Conformance</a>\n'
            f'  <a href="/coverage/method">Method</a>\n</nav>\n{CATALOG_SCRIPT}')



def explorer(name, suite, measured, *, label=None, units=None):
    groups = evidence_ui.groups(name, suite, measured)
    depth_options = ''.join(f'<option value="{key}">{escape(group["title"][:1].upper() + group["title"][1:])} ({len(group["indices"]):,})</option>'
                            for key, group in groups.items())
    depth = (f'<label>Case coverage<select id="{name}-depth"><option value="all">All cases</option>'
             f'{depth_options}</select></label>') if depth_options else ''
    outcomes = ''
    for key, counts in validation.backends(suite).items():
        for state, field in validation.OUTCOMES:
            if counts.get(field):
                outcomes += f'<option value="{escape(key)}:{state}">{escape(key)} · {field}</option>'
    label = label or SUITES[name][0]
    units = units or ("Test262 files and API entries" if name == "javascript" else "inventory features")
    if name == "cui":
        units = "bindings and header declarations"
    if name == "three":
        units = "exports and members"
    if name in {"raylib", "raygui"}:
        units = "public declarations"
    if name in {"json", "xml"}:
        units = "grammar productions"
    if name in SPREADSHEET_FORMATS:
        units = "schema entries and checks"
    if name in PY_LIB_SUITES:
        units = "public names"
    if name == "direct2d":
        units = "header declarations"
    if name == "libgdx":
        units = "public declarations"
    if name == "python":
        units = "inventory entries"
    if name == "java":
        units = "JLS sections and JDK declarations"
    gpu_note = ''
    if name == 'javascript':
        gpu_note = ('<p>WebGPU covers GPU*, NavigatorGPU and WGSLLanguageFeatures. WebGL includes core interfaces and '
                    'the ANGLE, EXT, KHR, OES, OVR and WEBGL extensions. '
                    'Both count JavaScript library entries, including untested ones. Receiver-only checks verify '
                    'that calls reject an invalid receiver. They do not demonstrate rendering, compute or CPU execution. '
                    'Use Case result to filter by backend.</p>')
    options = "".join(f"<option>{escape(c)}</option>" for c in suite["categories"])
    return f'''<details id="{name}-features" class="feature-explorer" data-suite="{name}">
      <summary>Explore all {suite['summary']['features']:,} {label} {units}</summary>
      {gpu_note}
      <div class="toolbar">
        <label>Find a feature<input id="{name}-query" type="search" placeholder="Feature, definition or case ID" /></label>
        <label>Category<select id="{name}-category"><option value="all">All categories</option>{options}</select></label>
        <label>Evidence state<select id="{name}-state"><option value="all">All states</option><option value="pass">Passed</option><option value="fail">Failing</option><option value="untested">Untested</option></select></label>
        {depth}
        <label>Case result<select id="{name}-outcome"><option value="all">All results</option><option value="pass">Passed</option><option value="fail">Failed</option>{outcomes}</select></label>
        <button type="button" id="{name}-reset">Reset</button><output id="{name}-count" aria-live="polite"></output>
      </div>
      <div class="table-wrap coverage-list" role="region" aria-label="{label} feature matrix" tabindex="0">
        <table id="{name}-table" class="feature-table"><thead><tr><th scope="col">Inventory feature / definition</th><th scope="col">Category</th><th scope="col">Evidence state / cases</th></tr></thead><tbody></tbody></table>
      </div>
      <p id="{name}-empty" hidden>No features match these filters.</p>
      <noscript><p>Enable JavaScript to search the feature matrix.</p></noscript>
    </details>'''


def reference_comparison(suite):
    if suite["name"] != "javascript":
        return ""
    summary = suite["summary"]
    passed = summary["passed"]
    comparable = passed + summary["failed"]
    if not comparable or not summary.get("unresolved"):
        return ""
    return (f'<p><strong>Reference agreement · {passed:,} / {comparable:,}.</strong> This compares files with a usable '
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


def benchmark_format(execution):
    """Current performance pages accept only current image measurements."""
    formats = [name for name in execution if re.fullmatch(r"ZX[0-9]{2}", name)]
    if formats != ["ZX01"]:
        raise ValueError("Expected ZX01 benchmark measurements")
    return "ZX01"


def python_performance():
    report = json.loads((SITE / "assets/python-benchmarks.json").read_text())
    zx = benchmark_format(next(iter(report["cases"].values()))["execution"])
    compiled = [escape(case["label"]) for case in report["cases"].values()
                if case["execution"][zx + " JIT"]["jit"]["iterations"]]
    active = ", ".join(compiled) or "none"
    medians = [case["medians_ms"] for case in report["cases"].values()]

    def faster(tier):
        return sum(row[tier] < row["CPython"] for row in medians)

    twice = sum(2 * row[zx + " JIT repeat"] <= row["CPython"] for row in medians)

    def timings(caption, tiers):
        rows = [(case["label"], [f'{case["medians_ms"][tier]:.2f} ms' for tier in tiers])
                for case in report["cases"].values()]
        return performance_table(caption, ["Workload", *tiers], rows)

    source = timings("Python source launch medians", ["CPython", zx + " first", zx + " repeat",
                                                       zx + " JIT first", zx + " JIT repeat"])
    prebuilt = timings("Prebuilt ZX Python medians", ["CPython", zx, zx + " JIT", zx + " AOT"])
    return (f'<h2 id="python-benchmark">Python core performance</h2>'
            f'<p>Median time from launch to exit over {report["runs"]} runs per workload and runtime on '
            f'{escape(report["system"])} {escape(report["machine"])}. Lower times are faster. '
            f'CPython {escape(report["python"])} runs the source in isolated mode.</p>'
            '<h3>From Python source</h3>'
            f'<p>With default settings, {zx} finished faster than CPython on '
            f'<strong>{faster(zx + " first")} of {len(medians)}</strong> workloads on the first run and '
            f'<strong>{faster(zx + " repeat")} of {len(medians)}</strong> on repeat runs. '
            f'With the loop JIT enabled, repeat runs took half the CPython time or less on '
            f'<strong>{twice} of {len(medians)}</strong> workloads.</p>'
            '<p><code>./ziran run file.py</code> checks the build on every launch. '
            f'With an empty cache, the compiler starts CPython to parse the source, then builds the {zx} image. '
            'Repeat runs reuse a verified image of the unchanged script. Every launch starts a new process. '
            f'The JIT columns use <code>ZIRAN_{zx}_JIT=1 ./ziran run file.py</code> and include loop compilation.</p>'
            f'{source}<h3>Prebuilt ZX programs</h3>'
            f'<p>{zx} runs a saved image in the interpreter. {zx} JIT opens the same image '
            f'and compiles hot loops during the run. {zx} AOT uses packaged native code. These times exclude '
            'building the image or package. The CPython column repeats the source measurement for comparison.</p>'
            f'{prebuilt}<p>Workloads with native loop iterations included {active}.</p>'
            '<p>Launch order rotates each round. Every run must match CPython’s output. '
            'Separate profiling runs verify which functions ran as native code. These programs exercise loops, '
            'lists, generators, dictionaries, strings and object methods. The Tk comparison below includes window creation and drawing.</p>'
            '<p><a href="/assets/python-benchmarks.json">Samples, profiles and hashes</a> · '
            '<a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/benchmarks/python">Benchmark source</a></p>')


def tk_performance():
    report = json.loads((SITE / "assets/tk-benchmarks.json").read_text())
    zx = benchmark_format(report["execution"])
    runs = len(report["samples"]["CPython"])
    heap = report["execution"][zx + " AOT"]["heap"]
    rows = [(engine, [f'{report["medians"][engine][key]:.2f} ms' for key in
             ("first_window_ms", "updates_ms", "launch_to_exit_ms", "process_cpu_ms")])
            for engine in ("CPython", "Cython", zx, zx + " AOT")]
    table = performance_table("Python Tk medians", ["Runtime", "First window", "120 updates", "Launch to exit", "Process CPU"], rows)
    return (f'<h2 id="tk-benchmark">Python and Tk performance</h2>'
            f'<p>Median of {runs} launches per runtime on Linux {escape(report["platform"])} with Tk {escape(report["tk"])} and Xvfb. '
            f'The same Python program ran under CPython {escape(report["python"])}, Cython {escape(report["cython"])} with embedded CPython, '
            f'the ZX interpreter with a saved {zx} image, and an ahead-of-time (AOT) build of the same image. '
            'Compilation is excluded. Lower times are faster.</p>'
            f'{table}<p>First window ends after the initial Tk update. Each button invocation changes the label, moves 20 rectangles '
            'and flushes idle drawing tasks. Separate validation runs compared final widget state and all 480 × 320 RGB pixels. '
            f'The {zx} AOT validation recorded {report["execution"][zx + " AOT"]["compiled"]:,} compiled calls and '
            f'{report["execution"][zx + " AOT"]["interpreted"]:,} interpreted calls. '
            f'In separate validation runs, {zx} AOT allocated {heap["allocated_objects"]:,} VM objects and spent '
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


# tests/zx-image/js_regexp_limits.js pins every one of these answers.
REGEXP_LIMITS = (
    (r'(.)\1', 'With the u flag, a reference treats two different lone surrogates as equal.'),
    ('(a??){1,3}', 'A counted loop stops early when its body prefers to match nothing: “aaaa” gives '
                   'an empty match, Node gives “aa”.'),
    (r'[\q{KM|x}]', 'With the flags i and v this finds “X”. Node 22 finds nothing.'),
    (r'\p{RGI_Emoji}', 'The properties RGI_Emoji, Basic_Emoji and Changes_When_NFKC_Casefolded are a '
                       'SyntaxError.'),
)


def regexp_limits():
    rows = ''.join(f'<li><code>{escape(pattern)}</code> {escape(text)}</li>'
                   for pattern, text in REGEXP_LIMITS)
    return ('<details id="regexp-limits"><summary>Known RegExp differences from Node</summary>'
            f'<ul>{rows}</ul></details>')


# Seen next to Chromium's pictures of the same pages, 23 December 2026.
CSS_LIMITS = (
    ('float, column-count, text-align: justify, text-indent, word-spacing, text-shadow, filter: blur(), '
     'font-variant: small-caps, writing-mode', 'These have no effect.'),
    ('::before, ::after', 'They are not drawn in windows and native HTML pages.'),
    ('text-decoration: overline, dotted, dashed, double, wavy', 'The line is not drawn.'),
    ('opacity', 'It has no effect on text inside a line.'),
    ('sub, sup', 'They are small, but stand on the line like other text.'),
    ('table', 'The border attribute draws no borders, and a table without a width fills the line.'),
    ('input', 'The types file, color, date and reset are plain fields.'),
    ('fieldset, legend', 'The frame is not drawn, and the title stands inside.'),
    ('a, span and other inline elements', 'They have no padding, border or margin of their own. Text beside '
                                          'one that holds a block starts a line of its own.'),
    ('display', 'contents leaves the box.'),
    ('select', 'With a line-height of its own, the rows of a list are that high. Chromium leaves them as '
               'high as the letters need.'),
    ('margin', 'Only in windows: <p>, <ul> and <ol> have 8 pixels on all sides and <li> has 2, and margins do '
               'not collapse. HTML pages do both as Chromium.'),
    ('vertical-align', 'An inline box always stands on the bottom of its line.'),
    ('line-height', 'Only in windows: normal makes a line 2 pixels higher than the letters of its font, and '
                    'letters of several sizes stand in the middle of a line instead of on it. Lines of '
                    'parts of a pixel are rounded.'),
    ('lh', 'Under line-height: normal it is 1.2 times the size of the text.'),
    ('letter-spacing', 'The last letter of a line has no space after it.'),
    ('text-decoration', 'Lines under and through a text are always 1 pixel thick.'),
    ('line-clamp', 'Lines in blocks inside the element are not counted, and the lines after the last one '
                   'are never painted.'),
    ('font-family', 'On Linux, a list that starts with an emoji font takes another font for its letters.'),
    ('border-width', 'In the layout, borders are not rounded to whole pixels of the display.'),
    ('border-radius', 'Round corners with a border or a gradient have coarser edges.'),
    ('color-scheme: dark', 'On the web, form controls stay light.'),
    ('select', 'Dragging over a list does not choose its options, and Ctrl does not clear a list with one '
               'choice. An <option> outside a list is not shown.'),
    ('svg', 'Many attributes and child elements are not drawn.'),
)


def css_limits():
    rows = ''.join(f'<li><code>{escape(name)}</code> {escape(text)}</li>'
                   for name, text in CSS_LIMITS)
    return ('<details id="css-limits"><summary>Known differences from Chromium</summary>'
            f'<ul>{rows}</ul></details>')


def section(name, suite, measured, *, grammar=None, packages=None):
    label, title, description = SUITES[name]
    if name == 'lua':
        manual, _, jit = lua_references(suite)
        title = escape(f'{manual} and {jit} extensions')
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
    backend_names = {}
    backend_label = "Backend"
    if name == "pascalscript":
        backend_label = "Stage"
        backend_names = {"compile": "Build ZX image", "zx": "Run ZX image", "source": "Run source"}
    if name in SPREADSHEET_FORMATS:
        backend_names["typescript/zx-spreadsheet"] = "TypeScript · ZX · portable spreadsheet"
        backend_names["typescript/zx-libspreadsheet"] = "TypeScript · ZX · Linux libspreadsheet"
    if name in {"csv", "tsv", "yaml"}:
        backend_names["typescript/zx"] = "TypeScript · ZX"
    if name in {"java", "go", "go-stdlib", "kotlin", "python", "raylib", "raygui", "direct2d"}:
        backend_label = "Stage"
        backend_names = {"compile": f"{label} to ZX", "zx": "ZX interpreter",
                         "portable": "Portable JavaScript interpreter", "native": "Native executable"}
        if name == "python":
            backend_names["browser"] = "C/Wasm runtime in Chromium"
    if name in {"marked", "xterm"}:
        frontend_names = {"c": "C", "ts": "TypeScript", "lua": "Lua"}
        backend_label = "Language and runtime"
        for key, language in frontend_names.items():
            backend_names[key] = backend_names[f"{key}-zx"] = f"{language} · ZX"
            backend_names[f"{key}-native"] = f"{language} · Native"
    if name in PY_LIB_SUITES:
        direct_java = any(item["path"] == "tests/coverage/pylibs/java.ts"
                          for item in measured.get("inputs", []))
        backend_label = "Language and runtime"
        backend_names = {
            "py-zx": "Python · ZX",
            "py-native": "Python · Native",
            "ts-zx": "TypeScript · ZX",
            "js-zx": "JavaScript · ZX",
            "java-zx": ("Java · ZX (module calls)" if direct_java else
                        "Java · ZX (C99 comparison binding)"),
            "lua-zx": "Lua · ZX",
            "c-zx": "C · ZX",
        }
    if name in {"ip", "tcpip", "json", "xml"}:
        backend_label = "Language and runtime"
        for frontend, language in (("c", "C"), ("java", "Java"),
                                   ("typescript", "TypeScript"), ("javascript", "JavaScript"),
                                   ("lua", "Lua"), ("python", "Python")):
            for runtime, title in (("zx", "ZX"), ("portable", "Portable"),
                                   ("native", "Native"), ("native-dom", "Native DOM host")):
                backend_names[f"{frontend}/{runtime}"] = f"{language} · {title}"
    backend_table = validation.backend_table(suite, backend_names, backend_label, label, evidence_ui.count)
    evidence = []
    for item in measured.get("inputs", []):
        # Link retired source files to their captured directory, never to the current compiler.
        if HISTORICAL_COMPILER.fullmatch(item["path"]):
            path = "Historical compiler source" if item["modified"] else "Historical compiler directory"
            source_url = f'https://git.waozi.xyz/ziran/ziran/src/commit/{measured["commit"]}/src/compiler'
        else:
            path = escape(item["path"])
            source_url = item.get("source_url") or f'https://git.waozi.xyz/ziran/ziran/src/commit/{measured["commit"]}/{item["path"]}'
        # Modified/untracked files have no immutable source link for these bytes.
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
    exclusion_label = 'Outside the adapter, counted as untested' if name == 'javascript' else 'Reference exclusions'
    exclusions = f'<details><summary>{exclusion_label} · {excluded_count:,}</summary><ul>{exclusion_rows}</ul></details>' if excluded else ""
    inputs = f'<details id="{name}-inputs"><summary>{label} inputs and source hashes</summary><ul class="evidence">{"".join(evidence)}</ul></details>' if evidence else ""
    sampling = ""
    if name == "javascript":
        sample = suite["sampling"]
        engines = Counter(result.get("reference") for result in suite["results"]
                          if result["feature"].startswith("test/") and result["status"] != "unresolved")
        sampling = (f'<p>Seed {sample["seed"]} · {sample["selected"]:,} selected / '
                    f'{sample["eligible"]:,} eligible files · {sample["eligible"] - sample["selected"]:,} unsampled · '
                    f'{sample["excluded_files"]:,} outside the adapter / {sample["eligible"] + sample["excluded_files"]:,} total Test262 JavaScript files. '
                    f'{s.get("unresolved", 0)} selected cases have no usable reference and remain untested in the comparison inventory. '
                    'Files outside the adapter remain untested. '
                    f'V8 established the expected result for {engines[None] + engines["core-js"]:,} files, '
                    f'{engines["core-js"]:,} of them with core-js polyfills for declared proposals. '
                    f'JavaScriptCore established {engines["jsc"]:,} and engine262 {engines["engine262"]:,}.</p>')
    if measured.get("freeze"):
        freeze = measured["freeze"]
        frozen_inputs = ("the compiler, interpreter, Three module, probe image, reference observations, native runtime and headers"
                         if name == "three" else "the compiler, interpreters, reference bundles, native runtime and headers")
        if name == "x-charts":
            frozen_inputs = "the compiler used for chart builds"
        if name == "xml":
            frozen_inputs = "the compiler and XML reference observations"
        sampling += ('<details><summary>Validated frozen execution artifacts</summary>'
                     f'<p>Source hashes matched before and after freezing {frozen_inputs}. '
                     'These artifacts remained unchanged through case execution.</p><ul>' +
                     ''.join(f'<li>{escape(key)}<code class="digest">SHA-256 {value}</code></li>' for key, value in freeze["artifacts"].items()) +
                     f'</ul><p class="digest">Capture SHA-256 {freeze["capture_sha256"]}</p></details>')
    unresolved = f'; {s["unresolved"]} unresolved' if s.get("unresolved") else ""
    units = "Test262 files and API entries" if name == "javascript" else "inventory features"
    if name == "cui":
        units = "bindings and header declarations"
    if name == "three":
        units = "exports and members"
    if name in {"raylib", "raygui"}:
        units = "public declarations"
    if name in {"json", "xml"}:
        units = "grammar productions"
    if name in SPREADSHEET_FORMATS:
        units = "schema entries and checks"
    if name in PY_LIB_SUITES:
        units = "public names"
    if name == "direct2d":
        units = "header declarations"
    if name == "libgdx":
        units = "public declarations"
    if name == "python":
        units = "inventory entries"
    if name == "java":
        units = "JLS sections and JDK declarations"
    gallery = ''
    breakdown = ''
    if name == 'go':
        library_run = packages['measurements']['go-stdlib']
        breakdown = coverage_go.breakdown(suite, measured, library_run)
        gallery = ('<a href="/coverage/go-stdlib">Package evidence</a>'
                   '<a href="/coverage/go-stdlib?depth=external#go-stdlib-features">Third-party packages</a>')
        sampling = ('<h3>Grammar measurement</h3>' + validation.provenance(grammar, measured) + sampling
                    + '<h3>Package measurement</h3>' + validation.provenance(packages['go-stdlib'], library_run)
                    + '<a href="/coverage/go-stdlib#go-stdlib-inputs">Package inputs and source hashes</a>')
    if name == 'go-stdlib':
        gallery = '<a href="/coverage/go">Go grammar and standard library</a>'
    if name == "python":
        programs = len({r['id'].split('.py-')[0] for r in suite['results']})
        gallery = f'<a href="#python-benchmark">Core benchmark</a><a href="#tk-benchmark">Tk benchmark</a><a href="/docs/python">Python language guide and limitations →</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/python/programs">View {programs} Python programs →</a>'
    if name == "java":
        gallery = '<a href="/docs/java">Java language guide →</a><a href="/coverage/libgdx">libGDX API coverage →</a>'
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
    examples_drilldown = python_library_examples(name) if name in PY_LIB_SUITES else ""
    passed, failed, untested = catalog_counts(name, suite)
    timestamp = measured["generated_at"]
    format_execution = ''
    format_scope = ''
    if name in SPREADSHEET_FORMATS:
        direction = 'Import and export are measured separately.'
        if name in {'ods', 'xlsx'}:
            direction += ' The portable workbook module also reads modified documents on ZX.'
        version, url = inventory_reference(name, suite)
        format_scope = (f'<p>The inventory combines schema declarations and file checks from <a href="{escape(url)}">{escape(version)}</a> '
                        f'on the Linux libspreadsheet service. {direction}</p>')
    if name in {'compression', 'csv', 'tsv', 'yaml', 'commonmark', 'gfm', *SPREADSHEET_FORMATS, *DOCUMENT_FORMATS}:
        artifacts = measured.get('artifacts', {})
        digests = '\n'.join(f'<p class="digest">Frozen {escape(key)} SHA-256 <code>{escape(value)}</code></p>'
                            for key, value in artifacts.items())
        # Keep large lists searchable without expanding thousands of paragraphs
        # or exceeding the publication size limit after HTML formatting.
        if len(artifacts) > 1000:
            digests = (f'\n<!-- prettier-ignore -->\n<details><summary>Artifact hashes ({len(artifacts):,})</summary>\n'
                       + digests + '\n</details>')
        format_execution = '<p>' + escape(measured.get('execution', 'Inventory only; no behavior executed')) + '</p>' + digests
    source_link = f'<a href="#{name}-inputs">Source hashes</a>' if inputs else ''
    return f'''<section id="{name}" aria-labelledby="{name}-title">
      <div class="suite-overview">
        <div>
          <h1 id="{name}-title">{title}</h1>
          {breakdown if name == "go" else validation.provenance(suite, measured)}
          <p><strong>{passed:,} / {s['features']:,} {units} passed.</strong> {failed:,} failing · {untested:,} untested.</p>
          {lua_breakdown(suite) if name == 'lua' else ''}
          <nav class="report-links" aria-label="{label} evidence">
            <a href="#{name}-features">Search inventory</a>
            <a href="#{name}-failures">Inventory failures ({s['failed']:,})</a>
            {consumer_links(name)}
            {source_link}{gallery}
          </nav>
          {evidence_ui.related_checks(name)}
          {regexp_limits() if name == 'javascript' else ''}
          {css_limits() if name == 'css' else ''}
          {site_formula.inventory(name)}
          <details><summary>Measurement details</summary>
            <p>{description}</p>
            <p>{s['passed']:,} / {s['cases']:,} cases passed, {s['failed']:,} failed{unresolved}.</p>
            {format_scope}{format_execution}
            {javascript_assertions(suite)}{reference_comparison(suite)}
            {evidence_ui.depth(name, suite, measured)}{evidence_ui.overview(name, suite, measured)}
            {sampling}
            <p class="measurement">{"Grammar · " if name == "go" else ""}<time datetime="{timestamp}">{timestamp.replace('T', ' ').replace('Z', ' UTC')}</time> · {reference_link(name, suite)}</p>
          </details>
        </div>
        {card(name, suite, detail=True)}
      </div>
      {examples_drilldown}
      <h2>Inventory by category</h2>
      <div class="table-wrap"><table class="inventory" aria-label="{label} inventory categories"><thead><tr><th scope="col">Category</th><th scope="col">Total</th><th scope="col">Passing</th><th scope="col">Failing</th><th scope="col">Untested</th></tr></thead><tbody>{"".join(rows)}</tbody></table></div>
      {recognition}{backend_table}
      {performance(name)}
      <details id="{name}-failures" class="case-failures"><summary>Observed failures · {s['failed']}</summary><ul>{failures or '<li>None observed.</li>'}</ul></details>
      {unresolved_details}{explorer(name, suite, measured)}
      <details><summary>Pinned {label} reference sources</summary><ul class="evidence">{sources}</ul></details>
      {exclusions}
      <p class="muted">{"Grammar · " if name == "go" else ""}Measured checkout base <code>{measured['commit']}</code>. Local source changes, where present, are identified by exact input hashes below. This is a saved local measurement, not a CI result.</p>
      {inputs}
    </section>'''


def python_uses_input_engine(results, inputs):
    """Match the selected programs' Stdin headers in tests/coverage/python/verify.ts."""
    # Historical input reports also require the full engine evidence.
    if any(row["feature"] == "builtin.input" for row in results):
        return True
    programs = {row["id"].removesuffix("-" + row["feature"]) for row in results if "id" in row}
    hashes = {item["path"]: item["sha256"] for item in inputs}
    for name in sorted(programs):
        path = "tests/coverage/python/programs/" + name
        if not re.fullmatch(r"[\w.-]+\.py", name) or path not in hashes:
            raise ValueError("Missing captured Python program")
        source = (ROOT / path).read_bytes()
        if hashlib.sha256(source).hexdigest() != hashes[path]:
            raise ValueError(f"Python program differs from frozen input: {name}")
        lines = source.decode("utf8").splitlines()
        if len(lines) > 1 and lines[1].startswith("# Stdin: "):
            stdin = json.loads(lines[1].removeprefix("# Stdin: "))
            if not isinstance(stdin, str):
                raise ValueError("Stdin must be a JSON string")
            if stdin:
                return True
    return False


def validated_capture(suite):
    measurement = suite.get("measurement")
    if measurement is None:
        return None
    expected_artifacts = {
        "lua": {"compiler", "runner", "zx-modules.so", "reference", "web_module", "web_wasm", "web_bridge", "native_host", "native_runtime", "native", "expected"},
        **{name: {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so"}
           for name in PY_LIB_SUITES},
        "requests": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so", "zx-modules.so"},
        "ip": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so", "lua_worker", "lua_module", "lua_wasm"},
        "json": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-modules.so", "lua_worker", "lua_module", "lua_wasm"},
        "xml": {"compiler", "reference"},
        **{name: {"compiler", "reference"} for name in ("cui", "love", "mui", "x-charts")},
        "html": {"compiler", "runner", "zx-html.so", "zx-modules.so", "input_probe", "markup_probe", "reference"},
        "javascript": {"compiler", "runner", "worker", "reference", "engine262", "native_runtime",
                       "native_headers", "zx-html.so", "web_worker", "web_module", "web_wasm"},
        "python": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers", "zx-http.so"},
        "raygui": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "raylib": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "direct2d": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "c": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "go": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "go-stdlib": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "kotlin": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "java": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "typescript": {"compiler", "runner", "worker", "reference", "native_runtime", "native_headers"},
        "three": {"compiler", "runner", "module", "image", "reference", "native_runtime", "native_headers"},
    }.get(suite["name"])
    if suite["name"] == "javascript":
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tools/runner/register.c" in inputs:
            expected_artifacts.add("zx-modules.so")
        if "modules/javascript/temporal.c" in inputs:
            expected_artifacts.add("library_worker")
        if "tests/coverage/javascript/api-worker.ts" in inputs:
            expected_artifacts.add("api_worker")
        if any(row["id"].startswith("api/") for row in suite["results"]):
            expected_artifacts.update({"library_worker", "library_programs"})
            required = {"tests/coverage/javascript/library.ts", "tests/coverage/typescript/programs.ts",
                        "tests/coverage/typescript/oracle.ts", "tests/coverage/portable.ts"}
            if not required <= inputs:
                raise ValueError("Missing JavaScript API measurement inputs")
    if suite["name"] in {"javascript", "typescript", "java"} and any(
            row["path"] == "tools/web/reader.mjs" for row in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("image_reader")
    if suite["name"] == "c" and any(item["path"] == "tests/coverage/python/providers.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-process.so")
    if suite["name"] == "python":
        # Input fixtures use the bundled web engine. Older captures and runs
        # limited to other fixtures did not build these three artifacts.
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tests/coverage/python/providers.c" in inputs:
            expected_artifacts.add("python_host")
        if "modules/process/command-host.c" in inputs:
            expected_artifacts.add("zx-process.so")
        if "tools/runner/register.c" in inputs:
            expected_artifacts.update({"zx-modules.so", "zx-html.so"})
        if "tests/coverage/web-engine.ts" in inputs and python_uses_input_engine(
                suite["results"], measurement["capture"]["inputs"]):
            expected_artifacts.update({"web_worker", "web_module", "web_wasm"})
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/process/node-descriptors.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("descriptors.node")
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/process/system.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-process.so")
    if suite["name"] == "go-stdlib" and any(item["path"] == "modules/time/instants.c"
            for item in measurement.get("capture", {}).get("inputs", [])):
        expected_artifacts.add("zx-modules.so")
    if suite["name"] == "typescript":
        # Use the frozen build inputs to identify older runs. A missing artifact
        # must never downgrade a measurement to an earlier set of requirements.
        inputs = {item["path"] for item in measurement.get("capture", {}).get("inputs", [])}
        if "tests/coverage/web-engine.ts" in inputs or "tools/native-env" in inputs:
            expected_artifacts.update({"web_worker", "web_module", "web_wasm"})
        if "tools/native-env" in inputs:
            expected_artifacts.add("zx-html.so")
        if "tools/runner/register.c" in inputs:
            expected_artifacts.add("zx-modules.so")
    if suite["name"] == "ip":
        for language in ("typescript", "javascript", "java", "c"):
            if language + "_wasm" in measurement.get("artifacts", {}):
                expected_artifacts.update(language + suffix for suffix in ("_worker", "_module", "_wasm"))
    if suite["name"] in {"ip", "json"} and "python_wasm" in measurement.get("artifacts", {}):
        expected_artifacts |= {"python_worker", "python_module", "python_wasm"}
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
    if suite["name"] in {"javascript", "typescript"}:
        # Older captures predate the shared SDK import inventory. Once both
        # kinds are captured, omitting the digest must not bypass the check.
        paths = {item["path"] for item in capture["inputs"]}
        required = {"modules/javascript/parents.c", "src/compiler/frontends/c99/include/math.h"}
        if required <= paths or "frozen_imports_sha256" in measurement:
            if not required <= paths:
                raise ValueError("Missing ECMAScript SDK imports")
            validation.verified_sdk_imports(suite, capture)
    if suite["name"] == "java" and ("image_reader" in expected_artifacts or "frozen_imports_sha256" in measurement):
        if "image_reader" not in expected_artifacts:
            raise ValueError("Missing Java image reader")
        validation.verified_sdk_imports(suite, capture)
    return capture


def update_documents(report_path, only=None):
    """Check every document observation before replacing any saved page."""
    suites = json.loads(report_path.read_text())['suites']
    expected = {only} if only is not None else set(DOCUMENT_SUITES)
    if (len(suites) != len(expected) or {s['name'] for s in suites} != expected
            or not expected.issubset(DOCUMENT_SUITES)):
        if only is not None:
            raise ValueError(f'Expected a single {only} document report')
        raise ValueError('Expected a complete coverage:documents report')
    for suite in suites:
        name = suite['name']
        validation.validate_scores(suite)
        measured = suite['measurement']
        if not measured.get('artifacts') or not measured.get('inputs'):
            raise ValueError(f'{name}: missing measured inputs or artifacts')
        for item in measured['inputs']:
            path = (ROOT / item['path']).resolve()
            if not path.is_relative_to(ROOT) or digest(path) != item['sha256']:
                raise ValueError(f'{name}: changed input {item["path"]}')
    for suite in suites:
        name = suite['name']
        measured = suite.pop('measurement')
        if (SITE / 'coverage' / f'{name}.html').exists():
            evidence_ui.record_comparison(name, read_snapshot(name), suite, measured)
        write_suite(name, suite, measured)
    return [suite['name'] for suite in suites]


def update(report_path, inputs_path=None, *, archive=False, runtime_revisions=None):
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
    validation.validate(report, suite, baseline, capture(name), archive=archive,
                        runtime_revisions=runtime_revisions)
    measured = {**baseline, "generated_at": report["generated_at"]}
    if archive:
        measured["archived_toolchain"] = True
        if runtime_revisions:
            measured["runtime_revisions"] = runtime_revisions
    if frozen is not None:
        measured["freeze"] = {key: value for key, value in suite["measurement"].items() if key != "capture"}
    if (SITE / 'coverage' / f'{name}.html').is_file():
        evidence_ui.record_comparison(name, read_snapshot(name), suite, measured)
    write_suite(name, suite, measured)
    print(f"Refreshed {name}: {suite['summary']['tested_feature_percent']}% inventory exercised")
    return name


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    rebuild = commands.add_parser("render", help="Rebuild the index, suite pages and method from saved measurements")
    rebuild.add_argument("--inventories-only", action="store_true",
                         help="Reformat saved inventory pages and shards without remeasuring exports or changing the index")
    rebuild.add_argument("--keep-stale", action="store_true",
                         help="Website build: keep the last verified numbers of an outdated report, with their date")
    rebuild.add_argument("--seed-history", action="store_true", help="Compare each suite with its previous published run")
    before = commands.add_parser("capture", help="Capture inputs immediately before running a suite")
    before.add_argument("suite", choices=SUITES)
    before.add_argument("--output", type=Path, required=True)
    platform = commands.add_parser('platform', help='Refresh one platform from saved measurements')
    platform.add_argument('name', help='Platform inventory name, for example android')
    documents = commands.add_parser("documents", help="Refresh reader pages from coverage:documents")
    documents.add_argument("--report", type=Path, required=True)
    documents.add_argument("--suite", choices=DOCUMENT_SUITES, help="Require exactly this reader in the report")
    after = commands.add_parser("update", help="Refresh one suite, preserving other saved measurements")
    after.add_argument("--report", type=Path, required=True)
    after.add_argument("--inputs", type=Path)
    after.add_argument("--archive", action="store_true", help="Label a verified frozen run from an earlier toolchain")
    after.add_argument("--runtime-revision", nargs=2, action="append", metavar=("RUNTIME", "COMMIT"),
                       help="Verify an archived library run against a published runtime commit")
    args = parser.parse_args()
    if args.command == "capture":
        if args.output.resolve().is_relative_to(ROOT):
            parser.error("Write measurement inputs outside the checkout")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(capture(args.suite), indent=2) + "\n")
    elif args.command == 'platform':
        catalog = saved_cards()
        entry = next((row for row in site_compatibility.platform_inventories() if row[0] == args.name), None)
        if entry is None:
            parser.error(f'Unknown platform: {args.name}')
        render_platform(catalog, *entry)
        format_catalog(catalog, [args.name])
    elif args.command == "documents":
        refresh_catalog(update_documents(args.report, args.suite))
    elif args.command == "render":
        site_evidence.keep_stale = args.keep_stale
        render(seed_history=args.seed_history, inventories_only=args.inventories_only)
    else:
        name = update(args.report, args.inputs, archive=args.archive, runtime_revisions=dict(args.runtime_revision or []))
        refresh_catalog([name])


if __name__ == "__main__":
    main()
