#!/usr/bin/env python3
"""Refresh a Coverage suite's chart, evidence and matrix from a local report."""

import argparse
import hashlib
from html import escape
import json
import math
from pathlib import Path
import re
import subprocess


ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / "site/coverage.html"
SUITES = {
    "react": ("React", "React API", "The inventory covers stable public exports of the pinned React production entry. The same TSX component runs with React DOM and as a compiled ZX view in Chromium. The cases exercise state updates, keyed children, reducers, refs, memoization and element helpers. ZX provides its own root binding and component wrapper. A failed import counts as a compiler failure."),
    "cui": ("CUI", "CUI widgets", "The inventory includes every public function in the pinned ziran/cui binding. Headless Chromium runs a compiled ZX view with the CUI software renderer and the browser C/Wasm host. Cases exercise layout, live pixels, named controls, editing, keyboard and pointer actions, ranges, charts and modal focus. This measurement covers the Ziran API in Chromium. It excludes unbound upstream functions and other platforms."),
    "mui": ("MUI", "Material UI components", "The inventory covers stable PascalCase default re-exports from the pinned Material UI entry. Chromium compares the same TSX with upstream Material UI and the ZX material module. Cases check selected interactions, accessible roles, element structure and layout. A passing case covers only its tested props and behavior."),
    "love": ("LÖVE", "LÖVE API", "Pinned LÖVE 11.5 API functions, callbacks, declared object methods and enum values across all modules. Compiled Lua exercises the C implementation on native Linux with private Xvfb and in headless Chromium with the browser C/Wasm and WebGL providers. Cases pass only when both backends pass. Unsupported APIs stay in the denominator. API coverage is separate from Lua language coverage; passing cases do not establish full LÖVE compatibility."),
    "css": ("CSS", "CSS engine", "Native computed declarations, logical box mappings, selectors, conditions, tokenization, numeric values, animation timing, gradient sampling, border painting and bounded grid track sizing/placement. Paired @supports queries test valid and invalid declarations and selectors. Media queries check recognition independently of device settings. Query results do not establish rendering support."),
    "c": ("C", "C99 frontend", "C99 TC3 section inventory: every leaf section of clauses 5 (environment), 6 (language) and 7 (library). Programs run first with the system C99 compiler. Ziran then checks diagnostics or runs the same program on the ZX interpreter, native executable and portable JavaScript interpreter. Unsupported libraries remain in the inventory. Section coverage does not establish full C99 conformance."),
    "lua": ("Lua", "Lua frontend", "Cases compare the official Lua 5.1.5 interpreter with the C ZX interpreter, generated native executable and browser C/Wasm runtime. A case passes only when all measured backends agree."),
    "html": ("HTML", "HTML engine", "Cases exercise the native HTML parser, form rules, input models and web APIs. A missing browser global fails its program before dependent calls run. Ten informational sections use document parsing only, with case IDs starting with reference-fragment-. These results do not establish browser conformance."),
    "typescript": ("TypeScript", "TypeScript frontend", "The pinned TypeScript checker validates syntax and library usage. Type checks compare valid and invalid programs. Executable cases also compare ZX, native and portable output with the reference."),
}


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT).decode().strip()


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def capture(name):
    paths = {"Makefile", "package.json", "package-lock.json", "ziran",
             "tests/coverage/run.ts", "tests/coverage/compiler.ts",
             "tests/coverage/inventory.schema.json", "tests/coverage/README.md",
             "scripts/site_coverage.py"}
    directories = [f"tests/coverage/{name}"]
    if name in {"c", "typescript"}:
        paths.add("tests/coverage/native.ts")
    if name in {"c", "typescript", "html"}:
        paths.add("tools/compiler-cache.py")
        paths.update(f"modules/host/{file}" for file in ("services.c", "services.h", "c_service.c", "c_service.h"))
    if name in {"html", "css"}:
        paths.add("tests/coverage/refresh.py")
    if name == "css":
        directories += ["src/ui/css"]
        paths.update(["src/app.h", "src/bundle_format.h", "src/numeric_text.h"])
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
    elif name == "love":
        # This standalone runner links the non-UI ZX runtime and LÖVE's own
        # graphics providers; CSS/layout and the C99 frontend are not its inputs.
        paths.difference_update({"tests/coverage/run.ts", "tests/coverage/README.md"})
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / "src").glob("*.h"))
        directories += ["src/zx", "src/compiler", "src/platform/web", "tools/web",
                        "modules/love", "modules/math", "modules/audio",
                        "modules/files", "modules/host", "modules/raster",
                        "modules/bytes", "modules/zip", "modules/crypto", "src/ui/html"]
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
        paths.update(str(p.relative_to(ROOT)) for p in (ROOT / directory).rglob("*") if p.is_file() and not any(part in {".git", "build", "node_modules"} for part in p.relative_to(ROOT).parts))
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


def reference_link(name, suite):
    source = suite["sources"][0]
    url = source.get("definitions", source["url"])
    if name == "typescript":
        url += "/internal/bundled/libs"
    version = ("Webref " if name == "css" else "") + suite["inventory_version"]
    label = SUITES[name][0]
    return (f'<a class="baseline" href="{escape(url)}" '
            f'aria-label="{label} reference, {escape(version)}">'
            f'Reference · {escape(version)}</a>')


def card(name, suite, measured):
    label = SUITES[name][0]
    s = suite["summary"]
    passed = sum(f["status"] == "pass" for f in suite["features"])
    failed = sum(f["status"] == "fail" for f in suite["features"])
    total = s["features"]
    circumference = 2 * math.pi * 44
    arc = circumference * passed / total
    fail_arc = circumference * failed / total
    timestamp = measured["generated_at"]
    return f'''<article class="standard-card" aria-labelledby="{name}-card-title">
      <div class="card-heading"><h2 id="{name}-card-title"><a href="{'/mui' if name == 'mui' else '#' + name}">{label}</a></h2>
        {reference_link(name, suite)}</div>
      <svg class="coverage-ring" viewBox="0 0 120 120" role="img" aria-labelledby="{name}-diagram-title">
        <title id="{name}-diagram-title">{label} inventory: {passed} features with passing cases, {failed} with failures, {s['untested_features']} untested, out of {total}.</title>
        <circle class="ring-track" cx="60" cy="60" r="44" />
        <circle class="ring-pass" cx="60" cy="60" r="44" stroke-dasharray="{arc:.5f} {circumference:.5f}" transform="rotate(-90 60 60)" />
        <circle class="ring-fail" cx="60" cy="60" r="44" stroke-dasharray="{fail_arc:.5f} {circumference:.5f}" stroke-dashoffset="{-arc:.5f}" transform="rotate(-90 60 60)" />
        <text class="ring-value" x="60" y="58" text-anchor="middle">{s['tested_feature_percent']:g}%</text>
        <text class="ring-label" x="60" y="73" text-anchor="middle">exercised</text>
      </svg>
      <p class="feature-total"><strong>{s['tested_features']:,}</strong> / {total:,} features exercised</p>
      <ul class="chart-key" aria-label="{label} feature evidence">
        <li><i class="swatch pass" aria-hidden="true"></i>{passed:,} passing</li>
        <li><i class="swatch fail" aria-hidden="true"></i>{failed:,} failing</li>
        <li><i class="swatch untested" aria-hidden="true"></i>{s['untested_features']:,} untested</li>
      </ul>
      <div class="case-total"><strong>{s['passed']:,} / {s['cases']:,}</strong> registered cases pass<span>{s['failed']} failing cases · {s['case_pass_percent']:g}% case pass rate</span></div>
      <p class="measurement">Measured <time datetime="{timestamp}">{timestamp.replace('T', ' ').replace('Z', ' UTC')}</time></p>
      <a class="detail-link" href="#{section_id(name)}">Inspect {label} evidence <span aria-hidden="true">→</span></a>
    </article>'''


def explorer(name, suite):
    label = SUITES[name][0]
    options = "".join(f"<option>{escape(c)}</option>" for c in suite["categories"])
    return f'''<details class="feature-explorer" data-suite="{name}">
      <summary>Explore all {suite['summary']['features']:,} {label} inventory features</summary>
      <div class="toolbar">
        <label>Find a feature<input id="{name}-query" type="search" placeholder="Feature, definition or case ID" /></label>
        <label>Category<select id="{name}-category"><option value="all">All categories</option>{options}</select></label>
        <label>Evidence state<select id="{name}-state"><option value="all">All states</option><option value="pass">Passing cases</option><option value="fail">Failing cases</option><option value="untested">Untested</option></select></label>
        <button type="button" id="{name}-reset">Reset</button><output id="{name}-count" aria-live="polite"></output>
      </div>
      <div class="table-wrap coverage-list" role="region" aria-label="{label} feature matrix" tabindex="0">
        <table id="{name}-table" class="feature-table"><thead><tr><th scope="col">Inventory feature / definition</th><th scope="col">Category</th><th scope="col">Evidence state / cases</th></tr></thead><tbody></tbody></table>
      </div>
      <p id="{name}-empty" hidden>No features match these filters.</p>
      <noscript><p>Enable JavaScript to search the feature matrix. The complete report is embedded in this page as <code>#snapshot-data</code>.</p></noscript>
    </details>'''


def failure_detail(result):
    detail = result.get("detail", "Failed registered assertions")
    return escape("\n".join(line.rstrip() for line in detail.splitlines()))


def section_id(name):
    # Historic #mui links open the standalone component library.
    return "mui-evidence" if name == "mui" else name


def section(name, suite, measured):
    label, title, description = SUITES[name]
    s = suite["summary"]
    coverage = "100% of inventory exercised" if s["features"] and not s["untested_features"] else "partial"
    rows = "".join(f'<tr><th scope="row">{escape(c)}</th>' + "".join(f"<td>{v[k]:,}</td>" for k in ["total", "passing", "failing", "untested"]) + "</tr>" for c, v in suite["categories"].items())
    failures = "".join(f"<li><code>{escape(r['id'])}</code><pre>{failure_detail(r)}</pre></li>" for r in suite["results"] if r["status"] == "fail")
    recognition = ""
    if "recognition" in suite:
        r = suite["recognition"]
        recognition = f'''<h3>Property recognition · {r['recognized']} / {r['total']}</h3><p>{r['percent']:g}% of property names have implementation branches. Partial value support counts as recognized; this does not measure rendering or complete value grammars.</p><details><summary>Recognized property names</summary><p><code>{escape(', '.join(r['names']))}</code></p></details>'''
    backends = suite["summary"].get("backends", {})
    backend_rows = "".join(f'<tr><th scope="row">{escape(k)}</th><td>{v["passed"]}</td><td>{v["failed"]}</td></tr>' for k, v in backends.items())
    backend_table = f'<h3>Execution backends</h3><div class="table-wrap"><table aria-label="{label} backend results"><thead><tr><th scope="col">Backend</th><th scope="col">Passed</th><th scope="col">Failed</th></tr></thead><tbody>{backend_rows}</tbody></table></div>' if backends else ""
    evidence = []
    for item in measured.get("inputs", []):
        path = escape(item["path"])
        # Modified/untracked files have no immutable source link for these bytes.
        source_url = item.get("source_url") or f'https://git.waozi.xyz/ziran/ziran/src/commit/{measured["commit"]}/{item["path"]}'
        link = f'<code>{path}</code>' if item["modified"] else f'<a href="{escape(source_url)}">{path}</a>'
        note = " · local source changes" if item["modified"] else ""
        evidence.append(f'<li>{link}{note}<code class="digest">SHA-256 {item["sha256"]}</code></li>')
    sources = "".join(f'<li><a href="{escape(x["url"])}">{escape(x["name"])}</a><code class="digest">SHA-256 {x["sha256"]}</code></li>' for x in suite["sources"])
    if name == "typescript":
        repository = escape(suite["sources"][0]["definitions"])
        sources += (f'<li><a href="{repository}/internal/bundled/libs">ESNext library declarations</a></li>'
                    f'<li><a href="{repository.replace("/tree/", "/blob/")}/internal/ast/kind_generated.go">AST syntax kinds</a></li>')
    excluded = suite.get("excluded", [])
    exclusion_rows = "".join(f'<li><a href="{escape(x["url"])}">{escape(x["name"])}</a>: {escape(x["reason"])}</li>' for x in excluded)
    exclusions = f'<details><summary>Reference exclusions · {len(excluded)}</summary><ul>{exclusion_rows}</ul></details>' if excluded else ""
    inputs = f'<details><summary>{label} inputs and source hashes</summary><ul class="evidence">{"".join(evidence)}</ul></details>' if evidence else ""
    gallery = '<a href="/mui">Browse live Material UI examples →</a>' if name == 'mui' else ''
    return f'''<section id="{section_id(name)}" aria-labelledby="{name}-title">
      <div class="section-head"><h2 id="{name}-title">{title} · {coverage}</h2>{gallery}<p>Local tests · {measured['generated_at']} · {reference_link(name, suite)}</p></div>
      <p><strong>{s['tested_features']:,} / {s['features']:,} inventory features exercised.</strong> {s['passed']} / {s['cases']} cases passed; {s['failed']} failed.</p>
      <p>{description}</p>
      <div class="table-wrap"><table aria-label="{label} inventory categories"><thead><tr><th scope="col">Category</th><th scope="col">Total</th><th scope="col">Passing</th><th scope="col">Failing</th><th scope="col">Untested</th></tr></thead><tbody>{rows}</tbody></table></div>
      {recognition}{backend_table}
      <details class="case-failures"><summary>Observed failures · {s['failed']}</summary><ul>{failures or '<li>None observed.</li>'}</ul></details>
      {explorer(name, suite)}
      <details><summary>Pinned {label} reference sources</summary><ul class="evidence">{sources}</ul></details>
      {exclusions}
      <p class="muted">Measured checkout base <code>{measured['commit']}</code>. Local source changes, where present, are identified by exact input hashes below. This is a saved local measurement, not a CI result.</p>
      {inputs}
    </section>'''


def update(report_path, inputs_path):
    report = json.loads(report_path.read_text())
    baseline = json.loads(inputs_path.read_text())
    name = baseline["suite"]
    suite, = [s for s in report["suites"] if s["name"] == name]
    if report["commit"] != baseline["commit"]:
        raise ValueError("Report checkout base differs from captured input base")
    current = {x["path"]: x["sha256"] for x in capture(name)["inputs"]}
    recorded = {x["path"]: x["sha256"] for x in baseline["inputs"]}
    changed = sorted(path for path in current.keys() | recorded.keys()
                     if current.get(path) != recorded.get(path))
    if changed:
        raise ValueError(f"Inputs changed during/after measurement; rerun: {changed}")
    text = PAGE.read_text()
    match = re.search(r'(<script type="application/json" id="snapshot-data">)(.*?)(</script>)', text, re.S)
    snapshot = json.loads(match[2])
    measured = {**baseline, "generated_at": report["generated_at"]}
    snapshot[name] = suite
    snapshot["measurements"][name] = measured
    # Escaping '<' keeps future fixture strings from closing the JSON script tag.
    serialized = json.dumps(snapshot, indent=2, ensure_ascii=False).replace("<", "\\u003c")
    text = text[:match.start(2)] + "\n" + serialized + "\n" + text[match.end(2):]
    pattern = rf'<article class="standard-card" aria-labelledby="{name}-card-title">.*?</article>'
    if re.search(pattern, text, re.S):
        text = re.sub(pattern, lambda _: card(name, suite, measured), text, count=1, flags=re.S)
    else:
        anchor = '<article class="standard-card" aria-labelledby="css-card-title">'
        text = text.replace(anchor, card(name, suite, measured) + "\n" + anchor, 1)
    pattern = rf'<section id="{section_id(name)}" aria-labelledby="{name}-title">.*?</section>'
    if re.search(pattern, text, re.S):
        text = re.sub(pattern, lambda _: section(name, suite, measured), text, count=1, flags=re.S)
    else:
        text = text.replace('<section id="css"', section(name, suite, measured) + '\n<section id="css"', 1)
    PAGE.write_text(text)
    print(f"Refreshed {name}: {suite['summary']['tested_feature_percent']}% inventory exercised")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    before = commands.add_parser("capture", help="Capture inputs immediately before running a suite")
    before.add_argument("suite", choices=SUITES)
    before.add_argument("--output", type=Path, required=True)
    after = commands.add_parser("update", help="Refresh one suite, preserving other saved measurements")
    after.add_argument("--report", type=Path, required=True)
    after.add_argument("--inputs", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "capture":
        if args.output.resolve().is_relative_to(ROOT):
            parser.error("Write measurement inputs outside the checkout")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(capture(args.suite), indent=2) + "\n")
    else:
        update(args.report, args.inputs)


if __name__ == "__main__":
    main()
