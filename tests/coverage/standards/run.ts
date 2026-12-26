import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { buildSync } from "esbuild";
import { freeze, freezeCompiler, freezeWorker } from "../freeze.ts";
import { decode } from "../../../src/zx/format.ts";
import { useCExecutor, webBindings } from "../../../src/platform/web/execution.ts";
import { ipCases } from "../ip/cases.ts";
import { cases as jsonCases, type JsonCase } from "../json/cases.ts";
import { cases as xmlCases } from "../xml/cases.ts";

const frontends = ["typescript", "javascript", "lua", "python", "java", "c"] as const;
type Frontend = (typeof frontends)[number];
type Observation = { lines?: string[]; error?: string };

function quote(text: string) {
  return JSON.stringify(text);
}

function program(
  frontend: Frontend,
  probe: string,
  entries: Pick<JsonCase, "input">[],
  api: string
) {
  const inputs = entries.map((item) => {
    if (frontend === "c" || frontend === "lua") {
      // C universal character names exclude control characters; Lua uses
      // decimal escapes instead of JSON's Unicode escapes.
      return (
        '"' +
        Array.from(item.input, (character) => {
          const value = character.codePointAt(0)!;
          if (character === '"' || character === "\\") {
            return "\\" + character;
          }
          if (value < 32) {
            return "\\" + value.toString(frontend === "lua" ? 10 : 8).padStart(3, "0");
          }
          return character;
        }).join("") +
        '"'
      );
    }
    return quote(item.input);
  });
  if (frontend === "typescript" || frontend === "javascript") {
    return `import { ${api} } from ${quote(probe)};\n${inputs.map((input) => `print(${api}.observe(${input}));`).join("\n")}\n`;
  }
  if (frontend === "lua") {
    return `local ${api} = require("./coverage_probe.c").${api}\n${inputs.map((input) => `print(${api}.observe(${input}))`).join("\n")}\n`;
  }
  if (frontend === "python") {
    return `from coverage_probe import ${api}\n${inputs.map((input) => `print(${api}.observe(${input}))`).join("\n")}\n`;
  }
  if (frontend === "java") {
    return `import coverage.${api};\npublic class Main {\n  public static void main(String[] args) {\n${inputs.map((input) => `    System.out.println(${api}.observe(${input}));`).join("\n")}\n  }\n}\n`;
  }
  return `#include <ziran_value.h>\nint main(void) {\n  zx_value api = zxv_import(${quote(probe)}, "${api}");\n  zx_value observe = zxv_get(api, zxv_string("observe"));\n${inputs.map((input) => `  zxv_print(zxv_call1(observe, zxv_string(${input})));`).join("\n")}\n  return 0;\n}\n`;
}

function reference(input: string) {
  try {
    return "accept " + JSON.stringify(JSON.parse(input));
  } catch {
    return "reject";
  }
}

export function json(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  return measureLiterals(root, scratch, env, "json");
}

export function ip(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  return measureLiterals(root, scratch, env, "ip");
}

function measureLiterals(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  suite: "json" | "ip"
) {
  const cases = suite === "ip" ? ipCases : jsonCases;
  const api = suite === "ip" ? "Ip" : "Json";
  const directory = path.join(scratch, suite);
  fs.mkdirSync(directory, { recursive: true });
  function run(command: string, args: string[]) {
    const result = spawnSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 180000,
      maxBuffer: 4 * 1024 * 1024
    });
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(result.stderr || `${path.basename(command)} exited ${result.status}`);
    }
    return result.stdout;
  }
  const expected: string[] =
    suite === "ip"
      ? JSON.parse(
          run("python3", [
            "tests/coverage/ip/reference.py",
            JSON.stringify(ipCases.map((x) => x.input))
          ])
        )
      : jsonCases.map((item) => {
          const observed = reference(item.input);
          if (observed.startsWith("accept ") !== item.accepted) {
            throw Error(
              `The pinned grammar fixture disagrees with the reference: ${item.id}`
            );
          }
          return observed;
        });
  if (expected.length !== cases.length) {
    throw Error("Reference result count mismatch");
  }
  const frozen = freeze(suite, root, directory, run);
  const extensions = {
    typescript: "ts",
    javascript: "js",
    lua: "lua",
    python: "py",
    java: "java",
    c: "c"
  };
  const observations: Record<string, Observation> = {};
  function observe(name: string, action: () => string) {
    try {
      const lines = action().trimEnd().split("\n");
      if (lines.length !== cases.length) {
        throw Error(`Expected ${cases.length} observations, got ${lines.length}`);
      }
      observations[name] = { lines };
    } catch (error) {
      observations[name] = { error: String(error).slice(0, 2400) };
    }
  }
  for (const frontend of frontends) {
    const folder = path.join(directory, frontend);
    fs.mkdirSync(folder);
    const probe = path.join(folder, "coverage_probe.c");
    fs.copyFileSync(path.join(root, `tests/coverage/${suite}/probe.c`), probe);
    const source = path.join(
      folder,
      frontend === "java" ? "Main.java" : `main.${extensions[frontend]}`
    );
    fs.writeFileSync(source, program(frontend, probe, cases, api));
    if (frontend === "java") {
      fs.writeFileSync(
        path.join(folder, "java.bindings"),
        `coverage.${api} ./coverage_probe.c\n`
      );
    }
    const image = path.join(folder, "main.zx");
    try {
      run(frozen.compiler, ["source", source, "-o", image]);
    } catch (error) {
      for (const backend of ["zx", "portable", "native"]) {
        observations[`${frontend}/${backend}`] = {
          error: String(error).slice(0, 2400)
        };
      }
      continue;
    }
    observe(`${frontend}/zx`, () => run(frozen.runner, [image]));
    // Use the engine that a web build picks for this image.
    const graph = decode(fs.readFileSync(image));
    if (useCExecutor(graph, webBindings(graph))) {
      observe(`${frontend}/portable`, () => {
        frozen.verifyInputs();
        const web = path.join(folder, "web");
        run(frozen.compiler, ["build", image, "--target", "web", "-o", web]);
        const worker = path.join(folder, "lua-portable.mjs");
        freezeWorker(
          root,
          path.join(root, "tests/coverage/standards/lua-portable.ts"),
          worker
        );
        frozen.verifyInputs();
        const module = web + "-native-module.mjs";
        frozen.addArtifacts({
          [`${frontend}_worker`]: worker,
          [`${frontend}_module`]: module,
          [`${frontend}_wasm`]: web + ".wasm"
        });
        return run(process.execPath, [worker, image, module]);
      });
    } else {
      observe(`${frontend}/portable`, () =>
        run(process.execPath, [frozen.worker, image])
      );
    }
    observe(`${frontend}/native`, () => run(frozen.native(image), []));
  }
  const results = cases.map((item, index) => {
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    for (const [name, observation] of Object.entries(observations)) {
      const actual = observation.lines?.[index];
      backends[name] = actual === expected[index] ? "pass" : "fail";
      if (backends[name] === "fail") {
        errors.push(
          `${name}: ${observation.error ?? `expected ${expected[index]}, got ${actual}`}`
        );
      }
    }
    return {
      id: item.id,
      feature: item.feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  });
  return Object.assign(results, {
    measurement: {
      ...frozen.finish(expected),
      reference:
        suite === "ip"
          ? `${run("python3", ["-V"]).trim()} ipaddress`
          : `Node ${process.versions.node} JSON.parse / JSON.stringify`,
      frontends: [...frontends],
      runners: [
        "ZX interpreter",
        "portable JavaScript runtime, or the C/Wasm runtime where a web build picks it",
        "compiled native"
      ]
    }
  });
}

export async function xml(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const directory = path.join(scratch, "xml");
  fs.mkdirSync(directory, { recursive: true });
  const { chromium } = await import("playwright-core");
  const browser = await chromium.launch({
    executablePath: "/usr/bin/chromium",
    headless: true
  });
  let expected: string[];
  const referenceVersion = browser.version();
  const external = xmlCases.filter((item) =>
    /^(dtd:|entity:|<!DOCTYPE)/.test(item.input)
  );
  const [expat, parsed] = JSON.parse(
    run("python3", [
      path.join(root, "tests/coverage/xml/external.py"),
      JSON.stringify(external.map((item) => item.input))
    ])
  );
  try {
    const page = await browser.newPage();
    const bundle = buildSync({
      stdin: {
        resolveDir: root,
        contents:
          "import { observe } from './tests/coverage/xml/observe.ts'; globalThis.xmlObservation = observe;"
      },
      bundle: true,
      platform: "browser",
      format: "iife",
      write: false
    });
    await page.addScriptTag({ content: bundle.outputFiles[0].text });
    const documents = await page.evaluate(
      (inputs) => inputs.map((input) => (globalThis as any).xmlObservation(input)),
      xmlCases.filter((item) => !external.includes(item)).map((item) => item.input)
    );
    let d = 0,
      e = 0;
    expected = xmlCases.map((item) =>
      external.includes(item) ? parsed[e++] : documents[d++]
    );
  } finally {
    await browser.close();
  }
  for (let index = 0; index < xmlCases.length; index++) {
    if (expected[index].startsWith("accept ") !== xmlCases[index].accepted) {
      throw Error(`XML fixture disagrees with reference: ${xmlCases[index].id}`);
    }
  }
  function run(command: string, args: string[]) {
    const result = spawnSync(command, args, {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 180000,
      maxBuffer: 4 * 1024 * 1024
    });
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(result.stderr || `${path.basename(command)} exited ${result.status}`);
    }
    return result.stdout;
  }
  const frozen = freezeCompiler("xml", root, directory, run);
  const extensions = {
    typescript: "ts",
    javascript: "js",
    lua: "lua",
    python: "py",
    java: "java",
    c: "c"
  };
  const observations: Record<string, Observation> = {};
  for (const frontend of frontends) {
    const folder = path.join(directory, frontend);
    fs.mkdirSync(folder);
    const probe = path.join(folder, "coverage_probe.c");
    fs.copyFileSync(path.join(root, "tests/coverage/xml/probe.c"), probe);
    fs.copyFileSync(
      path.join(root, "tests/coverage/xml/observe.ts"),
      path.join(folder, "observe.ts")
    );
    const source = path.join(
      folder,
      frontend === "java" ? "Main.java" : `main.${extensions[frontend]}`
    );
    fs.writeFileSync(source, program(frontend, probe, xmlCases, "Xml"));
    if (frontend === "java") {
      fs.writeFileSync(
        path.join(folder, "java.bindings"),
        "coverage.Xml ./coverage_probe.c\n"
      );
    }
    try {
      const lines = run(frozen.compiler, ["run", source]).trimEnd().split("\n");
      if (lines.length !== xmlCases.length) {
        throw Error(`Expected ${xmlCases.length} observations, got ${lines.length}`);
      }
      observations[frontend] = { lines };
    } catch (error) {
      observations[frontend] = { error: String(error).slice(0, 2400) };
    }
  }
  const results = xmlCases.map((item, index) => {
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    for (const [name, observation] of Object.entries(observations)) {
      const actual = observation.lines?.[index];
      backends[`${name}/native-dom`] = actual === expected[index] ? "pass" : "fail";
      if (actual !== expected[index]) {
        errors.push(
          `${name}: ${observation.error ?? `expected ${expected[index]}, got ${actual}`}`
        );
      }
    }
    return {
      id: item.id,
      feature: item.feature,
      status: errors.length ? ("fail" as const) : ("pass" as const),
      backends,
      ...(errors.length ? { detail: errors.join("\n") } : {})
    };
  });
  return Object.assign(results, {
    measurement: {
      ...frozen.finish(expected),
      reference: `Chromium ${referenceVersion} DOMParser and ${expat} DTD and external entity parser`,
      frontends: [...frontends],
      runners: ["native DOM host"]
    }
  });
}
