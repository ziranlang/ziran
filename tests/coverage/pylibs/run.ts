import { Worker } from "node:worker_threads";
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import ts from "typescript";
import { freeze } from "../freeze.ts";
import { tkinterBehavior } from "../tkinter/run.ts";
import { SUITE_CASES, type Probe } from "./cases.ts";
import { buildJavaDriver } from "./java.ts";

type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

type Inventory = {
  suite: string;
  sources: {
    name: string;
    version: string;
    url: string;
    sha256: string;
    license: string;
  }[];
  features: { id: string }[];
};

function approxEqual(a: unknown, b: unknown, tol: number): boolean {
  if (typeof a === "number" && typeof b === "number") {
    if (Number.isNaN(a) && Number.isNaN(b)) {
      return true;
    }
    return Math.abs(a - b) <= tol * Math.max(1, Math.abs(a), Math.abs(b));
  }
  if (Array.isArray(a) && Array.isArray(b)) {
    return a.length === b.length && a.every((v, i) => approxEqual(v, b[i], tol));
  }
  if (a !== null && b !== null && typeof a === "object" && typeof b === "object") {
    const ka = Object.keys(a as Record<string, unknown>);
    const kb = Object.keys(b as Record<string, unknown>);
    if (ka.length !== kb.length) {
      return false;
    }
    return ka.every(
      (k) =>
        Object.hasOwn(b as object, k) &&
        approxEqual(
          (a as Record<string, unknown>)[k],
          (b as Record<string, unknown>)[k],
          tol
        )
    );
  }
  return a === b;
}

function runCommand(cmd: string, args: string[], cwd: string, env: NodeJS.ProcessEnv) {
  const res = spawnSync(cmd, args, {
    cwd,
    env,
    encoding: "utf8",
    // Building the frozen SDK and optimizing a whole suite can each take minutes.
    // Keep the shorter deadline for executing each probe program.
    timeout:
      cmd === "make" ||
      (cmd === "sh" && args[1] === "make") ||
      (cmd === (process.env.CC ?? "cc") &&
        args.some((arg) => arg.endsWith("/program.c"))) ||
      (cmd === "clang" && args.some((arg) => arg.endsWith("/program.ll")))
        ? 1800000
        : 120000
  });
  if (res.error) {
    throw res.error;
  }
  if (res.status !== 0) {
    throw Error(
      res.stderr || `${path.basename(cmd)} exited with ${res.signal ?? res.status}`
    );
  }
  return res.stdout;
}

export function buildPythonDriver(imports: string[], probes: Probe[]): string {
  const lines = [
    ...imports,
    "from _json import encode_basestring as _quote_json",
    "def _to_json(v):",
    "    if v is None or v is True or v is False or isinstance(v, int) or isinstance(v, float) or isinstance(v, str):",
    "        return v",
    "    if isinstance(v, dict):",
    "        out = {}",
    "        for k in v:",
    "            out[str(k)] = _to_json(v[k])",
    "        return out",
    "    if isinstance(v, list) or isinstance(v, tuple) or (str(v).startswith('(') and str(v).endswith(')')):",
    "        out = []",
    "        for x in list(v):",
    "            out.append(_to_json(x))",
    "        return out",
    "    try:",
    "        _num_check = v + 0.0",
    "        return v",
    "    except:",
    "        pass",
    "    return str(v)",
    "def _json_str(v):",
    "    if v is None: return 'null'",
    "    if v is True: return 'true'",
    "    if v is False: return 'false'",
    "    if isinstance(v, int) or isinstance(v, float): return str(v)",
    "    if isinstance(v, str):",
    "        return _quote_json(v)",
    "    if isinstance(v, list):",
    "        parts = []",
    "        for x in v:",
    "            parts.append(_json_str(x))",
    "        return '[' + ','.join(parts) + ']'",
    "    if isinstance(v, dict):",
    "        parts = []",
    "        for k in sorted(v.keys()):",
    "            parts.append(_json_str(str(k)) + ':' + _json_str(v[k]))",
    "        return '{' + ','.join(parts) + '}'",
    "    try:",
    "        _num_check = v + 0.0",
    "        return str(v)",
    "    except:",
    "        pass",
    "    return _json_str(str(v))"
  ];
  for (let i = 0; i < probes.length; i++) {
    lines.push(`def _case_${i}():`);
    for (const stmt of probes[i].pySetup ?? []) {
      lines.push(`    ${stmt}`);
    }
    lines.push(`    return ${probes[i].py}`);
    lines.push(`print(_json_str(_to_json(_case_${i}())))`);
  }
  return lines.join("\n") + "\n";
}

export function buildTsDriver(
  root: string,
  mods: Record<string, string>,
  probes: Probe[]
): string {
  const lines = [`import { print } from "ziran";`];
  for (const [alias, file] of Object.entries(mods)) {
    const modPath = JSON.stringify(path.join(root, "modules", file));
    lines.push(`import * as ${alias} from ${modPath};`);
  }
  lines.push("export function main(): void {");
  for (let i = 0; i < probes.length; i++) {
    lines.push(`  {`);
    for (const stmt of probes[i].tsSetup ?? []) {
      lines.push(`    ${stmt}`);
    }
    lines.push(`    print(JSON.stringify(${probes[i].ts}));`);
    lines.push(`  }`);
  }
  lines.push("}");
  return lines.join("\n") + "\n";
}

export function buildLuaDriver(
  dir: string,
  root: string,
  mods: Record<string, string>,
  probes: Probe[]
): string {
  const realDir = fs.realpathSync(dir);
  const lines: string[] = [];
  for (const [alias, file] of Object.entries(mods)) {
    const targetMod = fs.realpathSync(path.join(root, "modules", file));
    let rel = path.relative(realDir, targetMod).replace(/\\/g, "/");
    if (!rel.startsWith(".")) {
      rel = `./${rel}`;
    }
    const modPath = JSON.stringify(rel);
    lines.push(`local ${alias} = require(${modPath})`);
  }
  lines.push("local function _jstr(v)");
  lines.push("  if v == nil then return 'null' end");
  lines.push("  if type(v) == 'boolean' then return v and 'true' or 'false' end");
  lines.push("  if type(v) == 'number' then return tostring(v) end");
  lines.push("  if type(v) == 'string' then");
  lines.push(String.raw`    local s = v:gsub('\\', '\\\\'):gsub('"', '\\"')`);
  lines.push(
    String.raw`    s = s:gsub('%c', function(c) return string.format('\\u%04x', string.byte(c)) end)`
  );
  lines.push(`    return '"' .. s .. '"'`);
  lines.push("  end");
  lines.push("  if type(v) == 'table' then");
  lines.push("    local out = {}");
  // Lua exposes both ZX records and sequences as tables; only sequences have a length.
  lines.push("    local sequence, length = pcall(function() return #v end)");
  lines.push("    if sequence and length > 0 then");
  lines.push("      for i = 1, length do out[i] = _jstr(v[i]) end");
  lines.push("      return '[' .. table.concat(out, ',') .. ']'");
  lines.push("    end");
  lines.push("    local keys = {}");
  lines.push("    for k, _ in pairs(v) do keys[#keys + 1] = tostring(k) end");
  lines.push("    if #keys > 0 then");
  lines.push("      table.sort(keys)");
  lines.push("      for i = 1, #keys do");
  lines.push("        local k = keys[i]");
  lines.push("        out[i] = _jstr(k) .. ':' .. _jstr(v[k])");
  lines.push("      end");
  lines.push("      return '{' .. table.concat(out, ',') .. '}'");
  lines.push("    end");
  lines.push("    return sequence and '[]' or '{}'");
  lines.push("  end");
  lines.push("  return _jstr(tostring(v))");
  lines.push("end");
  for (let i = 0; i < probes.length; i++) {
    lines.push("do");
    for (const stmt of probes[i].luaSetup ?? []) {
      lines.push(`  ${stmt}`);
    }
    lines.push(`  print(_jstr(${probes[i].lua}))`);
    lines.push("end");
  }
  return lines.join("\n") + "\n";
}

export function buildCDriver(
  root: string,
  mods: Record<string, string>,
  probes: Probe[]
): string {
  const lines = [`#include <zx.h>`];
  lines.push("static void _emit(Value v) {");
  lines.push("  zxv_print(zxv_json_stringify(v));");
  lines.push("}");
  for (let i = 0; i < probes.length; i++) {
    lines.push(`static void _case_${i}(void) {`);
    for (const [alias, file] of Object.entries(mods)) {
      const modPath = JSON.stringify(path.join(root, "modules", file));
      if (
        probes[i].c.includes(alias + "(") ||
        (probes[i].cSetup ?? []).some((s) => s.includes(alias + "("))
      ) {
        lines.push(`  #define ${alias}(sym) zx_import(${modPath}, #sym)`);
      }
    }
    for (const stmt of probes[i].cSetup ?? []) {
      lines.push(`  ${stmt}`);
    }
    lines.push(`  _emit(${probes[i].c});`);
    for (const alias of Object.keys(mods)) {
      if (
        probes[i].c.includes(alias + "(") ||
        (probes[i].cSetup ?? []).some((s) => s.includes(alias + "("))
      ) {
        lines.push(`  #undef ${alias}`);
      }
    }
    lines.push("}");
  }
  lines.push("int main(void) {");
  for (let i = 0; i < probes.length; i++) {
    lines.push(`  _case_${i}();`);
  }
  lines.push("  return 0;");
  lines.push("}");
  return lines.join("\n") + "\n";
}

export function runPyLibSuite(
  name: string,
  reference: Inventory,
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv
): Result[] {
  if (name !== "requests") {
    return measure(name, reference, root, scratch, env);
  }
  const port = new Int32Array(new SharedArrayBuffer(4));
  const server = new Worker(path.join(root, "tests/coverage/pylibs/http.mjs"), {
    workerData: port.buffer
  });
  try {
    Atomics.wait(port, 0, 0, 10000);
    const bound = Atomics.load(port, 0);
    if (bound <= 0) {
      throw Error("Requests loopback server failed to start");
    }
    const local = { ...env };
    for (const key of Object.keys(local)) {
      if (/^(all|http|https|no)_proxy$/i.test(key)) {
        delete local[key];
      }
    }
    local.NO_PROXY = "127.0.0.1";
    return measure(name, reference, root, scratch, local, `http://127.0.0.1:${bound}`);
  } finally {
    void server.terminate();
  }
}

function measure(
  name: string,
  reference: Inventory,
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  httpBase?: string
): Result[] {
  const spec = SUITE_CASES[name];
  if (!spec) {
    throw Error(`Missing pylib case suite for ${name}`);
  }
  const observedSources = JSON.parse(
    runCommand(
      "python3",
      [
        "-c",
        `
import json, sys
sys.path.insert(0, sys.argv[1])
import refresh
if sys.implementation.name != 'cpython' or sys.version.split()[0] != refresh.PINNED['python']:
    raise ValueError('The pinned CPython version is required')
spec = refresh.SUITES[sys.argv[2]]
print(json.dumps([refresh.source_info(module, spec) for module in spec['modules']]))
`,
        path.join(root, "tests/coverage/pylibs"),
        name
      ],
      root,
      env
    )
  );
  if (JSON.stringify(observedSources) !== JSON.stringify(reference.sources)) {
    throw Error(`${name}: reference modules differ from the pinned inventory inputs`);
  }
  const featureSet = new Set(reference.features.map((f) => f.id));
  const caseIds = new Set<string>();
  for (const probe of spec.probes) {
    if (!probe.id || caseIds.has(probe.id)) {
      throw Error(`Empty or duplicate ${name} case ID: ${probe.id}`);
    }
    caseIds.add(probe.id);
    if (!featureSet.has(probe.feature)) {
      throw Error(
        `Probe ${probe.id} references unknown feature ${probe.feature} in ${name}`
      );
    }
  }
  const dir = path.join(scratch, `pylib-${name}`);
  fs.mkdirSync(dir, { recursive: true });
  const frozen = freeze(
    name as Parameters<typeof freeze>[0],
    root,
    dir,
    (cmd, args) => runCommand(cmd, args, root, env),
    { pythonLibrary: true }
  );
  const { compiler, runner, native, sourceRoot } = frozen;
  const compilerEnv = { ...env, ZIRAN_ROOT: sourceRoot };
  function compile(source: string, image: string) {
    runCommand(compiler, ["source", source, "-o", image], root, compilerEnv);
  }

  // Each backend must create its own fixtures, including the reference interpreter.
  const runTarget = (cmd: string, args: string[]) => {
    const cwd = fs.mkdtempSync(path.join(dir, "run-"));
    try {
      return name === "tkinter" && !env.DISPLAY
        ? runCommand(path.join(root, "tools/private-display"), [cmd, ...args], cwd, env)
        : runCommand(cmd, args, cwd, env);
    } finally {
      fs.rmSync(cwd, { recursive: true, force: true });
    }
  };

  const endpoint = JSON.stringify(httpBase);
  // Bound the size of generated programs and native compiler memory. Each
  // batch uses the same frozen runtime, imports and original inventory order.
  const expectedLines: string[] = [];
  const results: Result[] = [];
  const batchSize = name === "numpy" ? 600 : Math.max(1, spec.probes.length);
  for (let offset = 0; offset < spec.probes.length; offset += batchSize) {
    const probes = spec.probes.slice(offset, offset + batchSize);
    const pySrc =
      (httpBase ? `HTTP_BASE = ${endpoint}\n` : "") +
      buildPythonDriver(spec.pyImports, probes);
    const pyFile = path.join(dir, "probe.py");
    fs.writeFileSync(pyFile, pySrc);
    const referenceLines = runTarget("python3", [pyFile]).trimEnd().split("\n");
    if (referenceLines.length !== probes.length) {
      throw Error(
        `${name}: CPython emitted ${referenceLines.length} lines, expected ${probes.length}`
      );
    }

    const tsFile = path.join(dir, "probe.ts");
    const jsFile = path.join(dir, "probe.js");
    const javaFile = path.join(dir, "Main.java");
    const luaFile = path.join(dir, "probe.lua");
    const cFile = path.join(dir, "probe.c");
    fs.writeFileSync(
      tsFile,
      (httpBase ? `const HTTP_BASE = ${endpoint};\n` : "") +
        buildTsDriver(sourceRoot, spec.mods, probes)
    );
    fs.writeFileSync(
      jsFile,
      ts.transpileModule(fs.readFileSync(tsFile, "utf8"), {
        compilerOptions: {
          target: ts.ScriptTarget.ESNext,
          module: ts.ModuleKind.ESNext
        }
      }).outputText
    );
    fs.writeFileSync(
      luaFile,
      (httpBase ? `local HTTP_BASE = ${endpoint}\n` : "") +
        buildLuaDriver(dir, sourceRoot, spec.mods, probes)
    );
    fs.writeFileSync(
      cFile,
      (httpBase ? `#define HTTP_BASE ${endpoint}\n` : "") +
        buildCDriver(sourceRoot, spec.mods, probes)
    );

    const backendOutputs: Record<string, string[]> = {};
    const backendErrors: Record<string, string> = {};

    const pyImg = path.join(dir, "probe-py.zx");
    const tsImg = path.join(dir, "probe-ts.zx");
    const luaImg = path.join(dir, "probe-lua.zx");
    const cImg = path.join(dir, "probe-c.zx");
    const jsImg = path.join(dir, "probe-js.zx");
    const javaImg = path.join(dir, "probe-java.zx");

    const targets: [string, () => string[]][] = [
      [
        "py-zx",
        () => {
          compile(pyFile, pyImg);
          return runTarget(runner, [pyImg]).trimEnd().split("\n");
        }
      ],
      ["py-native", () => runTarget(native(pyImg), []).trimEnd().split("\n")],
      [
        "ts-zx",
        () => {
          compile(tsFile, tsImg);
          return runTarget(runner, [tsImg]).trimEnd().split("\n");
        }
      ],
      [
        "js-zx",
        () => {
          compile(jsFile, jsImg);
          return runTarget(runner, [jsImg]).trimEnd().split("\n");
        }
      ],
      [
        "java-zx",
        () => {
          const java = buildJavaDriver(sourceRoot, spec.mods, probes, httpBase);
          fs.writeFileSync(javaFile, java.source);
          fs.writeFileSync(path.join(dir, "java_imports.c"), java.imports);
          fs.writeFileSync(path.join(dir, "java.bindings"), java.bindings);
          fs.copyFileSync(
            path.join(sourceRoot, "tests/coverage/pylibs/java_values.c"),
            path.join(dir, "java_values.c")
          );
          compile(javaFile, javaImg);
          return runTarget(runner, [javaImg]).trimEnd().split("\n");
        }
      ],
      [
        "lua-zx",
        () => {
          compile(luaFile, luaImg);
          return runTarget(runner, [luaImg]).trimEnd().split("\n");
        }
      ],
      [
        "c-zx",
        () => {
          compile(cFile, cImg);
          return runTarget(runner, [cImg]).trimEnd().split("\n");
        }
      ]
    ];

    for (const [bname, exec] of targets) {
      try {
        backendOutputs[bname] = exec();
        if (backendOutputs[bname].length !== probes.length) {
          throw Error(
            `${bname}: expected ${probes.length} observations, got ${backendOutputs[bname].length}`
          );
        }
      } catch (err) {
        backendErrors[bname] = String(err).slice(0, 600);
      }
    }

    const batch = probes.map((probe, idx): Result => {
      const expected = JSON.parse(referenceLines[idx]);
      const backends: Record<string, string> = {};
      const details: string[] = [];
      for (const [bname] of targets) {
        if (backendErrors[bname]) {
          backends[bname] = "fail";
          details.push(`${bname}: ${backendErrors[bname]}`);
          continue;
        }
        const line = backendOutputs[bname]?.[idx];
        if (line === undefined) {
          backends[bname] = "fail";
          details.push(`${bname}: missing line ${idx}`);
          continue;
        }
        try {
          const actual = JSON.parse(line);
          if (approxEqual(actual, expected, probe.tol ?? 1e-6)) {
            backends[bname] = "pass";
          } else {
            backends[bname] = "fail";
            details.push(
              `${bname}: expected ${JSON.stringify(expected)}, got ${JSON.stringify(actual)}`
            );
          }
        } catch (e) {
          backends[bname] = "fail";
          details.push(`${bname}: invalid JSON ${JSON.stringify(line)}: ${String(e)}`);
        }
      }
      return {
        id: `${name}-${probe.id}`,
        feature: probe.feature,
        status: details.length ? "fail" : "pass",
        backends,
        ...(details.length ? { detail: details.join("\n") } : {})
      };
    });
    expectedLines.push(...referenceLines);
    results.push(...batch);
  }
  if (name === "tkinter") {
    const tk = tkinterBehavior(root, dir, env, featureSet, compile, runner, native);
    results.push(...tk.results);
    expectedLines.push(...tk.reference);
  }
  return Object.assign(results, {
    measurement: {
      ...frozen.finish(expectedLines),
      reference: reference.sources,
      frontends: ["python", "typescript", "javascript", "lua", "java", "c"],
      runners: [
        "ZX interpreter (Lua uses native compiler host)",
        "Python native executable"
      ]
    }
  });
}
