import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import type { Probes } from "./probes.ts";

export type Observation = string | { node: string; chromium: string };

type Command = (
  executable: string,
  argv: string[],
  cwd: string
) => {
  ok: boolean;
  stdout: string;
  stderr: string;
};

export function prepareOracle(directory: string, probes: Probes, command: Command) {
  const checker = path.join(
    path.dirname(
      fileURLToPath(import.meta.resolve("typescript-reference/package.json"))
    ),
    "lib/tsc.js"
  );
  // TypeScript has already staged its frozen tools in this private directory.
  fs.mkdirSync(directory, { recursive: true });
  const write = (name: string, contents: string) =>
    fs.writeFileSync(path.join(directory, name), contents + "\n");
  write("package.json", '{"type":"module"}');
  write(
    "helper.ts",
    "export const n = 8, m = 5; export default 11; export interface Point {x: number}"
  );
  write("data.json", '{"n":7}');
  write(
    "oracle.d.ts",
    `declare module "ziran" { export function print(...values: unknown[]): void; }
    declare namespace JSX { interface IntrinsicElements { [name: string]: { id?: string; className?: string } } }
    declare function createElement(tag: string, props: unknown, ...children: unknown[]): object;
    declare function Fragment(props: unknown): object;`
  );
  const ids = new Set<string>();
  function fixture(id: string, source: string, tsx = false) {
    if (ids.has(id) || !/^[\w.-]+$/.test(id)) {
      throw Error(`Bad or duplicate TypeScript fixture id: ${id}`);
    }
    ids.add(id);
    const filename = id + (tsx ? ".tsx" : ".ts");
    fs.writeFileSync(
      path.join(directory, filename),
      'import {print} from "ziran";\n' + source + "\n",
      { flag: "wx" }
    );
    return filename;
  }
  const files = probes.programs.map(
    ({ id, source, dependency, tsx, browser, secureContext }) => {
      if (secureContext && !browser) {
        throw Error(`Secure context requires a browser program: ${id}`);
      }
      const filename = fixture(id, source, tsx);
      if (dependency !== undefined) {
        write(id + "-module.ts", dependency);
      }
      return filename;
    }
  );
  for (const { id, valid } of probes.contracts) {
    files.push(fixture(id, valid));
  }
  function check(entries: string[], noEmit: boolean) {
    write(
      "tsconfig.json",
      JSON.stringify({
        compilerOptions: {
          target: "ESNext",
          module: "ESNext",
          moduleResolution: "bundler",
          strict: true,
          types: [],
          lib: ["ESNext", "DOM"],
          outDir: "oracle",
          noEmit,
          resolveJsonModule: true,
          rewriteRelativeImportExtensions: true,
          jsx: "react",
          jsxFactory: "createElement",
          jsxFragmentFactory: "Fragment"
        },
        files: ["oracle.d.ts", ...entries]
      })
    );
    return command(
      process.execPath,
      [checker, "-p", "tsconfig.json", "--pretty", "false"],
      directory
    );
  }
  // The checker rejects names differing only in case within one project
  // (Window/window and WebGL viewport/VIEWPORT). Keep both real modules and
  // their stable case IDs, checking each spelling in a separate invocation.
  const occurrences = new Map<string, number>();
  const projects: string[][] = [];
  for (const file of files) {
    const key = file.toLowerCase();
    const index = occurrences.get(key) ?? 0;
    occurrences.set(key, index + 1);
    (projects[index] ??= []).push(file);
  }
  for (const project of projects) {
    const checked = check(project, false);
    if (!checked.ok) {
      throw Error(
        `Invalid TypeScript reference fixtures:\n${checked.stdout}${checked.stderr}`
      );
    }
  }

  // TypeScript suppresses semantic diagnostics in the presence of parse
  // errors. Check parser recovery separately. Match each error to its own file.
  const negatives = new Map<string, string>();
  const recovery: string[] = [];
  for (const { id, source, diagnostic, tsx, parseError } of probes.rejections) {
    const file = fixture(id, source, tsx);
    negatives.set(file, diagnostic);
    if (parseError || diagnostic === "TS1146" || diagnostic === "TS1433") {
      recovery.push(file);
    }
  }
  for (const { id, invalid } of probes.contracts) {
    negatives.set(fixture(id + "-invalid", invalid), "TS2322");
  }
  function reject(entries: string[]) {
    const result = check(entries, true);
    const output = result.stdout + result.stderr;
    const diagnostics = new Map<string, string[]>();
    for (const match of output.matchAll(/^(.+?\.tsx?)\(\d+,\d+\): error (TS\d+):/gm)) {
      const name = path.basename(match[1]);
      const codes = diagnostics.get(name) ?? [];
      codes.push(match[2]);
      diagnostics.set(name, codes);
    }
    const missing = entries.filter(
      (name) => !diagnostics.get(name)?.includes(negatives.get(name)!)
    );
    if (result.ok || missing.length) {
      const relevant = output
        .split("\n")
        .filter((line) => missing.some((name) => line.includes(name)));
      throw Error(
        `Reference rejection mismatch in ${missing.slice(0, 10).join(", ")}\n${(relevant.join("\n") || output).slice(0, 2500)}`
      );
    }
  }
  // A code such as TS1005 can occur in both parser and checker diagnostics.
  const semantic = [...negatives.keys()].filter((file) => !recovery.includes(file));
  if (semantic.length) {
    reject(semantic);
  }
  if (recovery.length) {
    reject(recovery);
  }

  fs.mkdirSync(path.join(directory, "node_modules/ziran"), { recursive: true });
  write("node_modules/ziran/package.json", '{"type":"module","exports":"./index.js"}');
  write(
    "node_modules/ziran/index.js",
    `export function print(...values) {
    globalThis.coverageLines.push(values.map(String).join(" "));
  }`
  );
  write(
    "oracle-run.js",
    `import { readFileSync } from "node:fs";
    import { registerHooks } from "node:module";
    // The checker resolves modules as a bundler does. There a JSON module also
    // exports each of its keys, which Node's own JSON modules do not.
    registerHooks({
      resolve(name, context, next) {
        return name.endsWith(".json")
          ? {
              url: new URL(name, context.parentURL).href + "?module",
              format: "module",
              importAttributes: {},
              shortCircuit: true
            }
          : next(name, context);
      },
      load(url, context, next) {
        if (!url.endsWith(".json?module")) return next(url, context);
        const value = JSON.parse(readFileSync(new URL(url), "utf8"));
        const names = Object.keys(value).filter(key => /^[A-Za-z_$][\\w$]*$/.test(key));
        const source = [
          "const value = " + JSON.stringify(value),
          "export default value",
          ...names.map(key => "export const " + key + " = value." + key)
        ].join(";\\n");
        return { format: "module", source, shortCircuit: true };
      }
    });
    const results = {};
    globalThis.Fragment = props => props;
    globalThis.createElement = (tag, props, ...children) => ({tag, props, children});
    for (const id of ${JSON.stringify(probes.programs.filter((p) => !p.browser).map(({ id }) => id))}) {
      globalThis.coverageLines = [];
      const fixture = await import("./oracle/" + id + ".js");
      await fixture.main();
      if (!coverageLines.length) throw Error("No output from " + id);
      results[id] = coverageLines.join("\\n");
    }
    console.log(JSON.stringify(results));`
  );
}

export function oracle(
  directory: string,
  probes: Probes,
  command: Command,
  referenceNode: string,
  nodeOptions: string[] = [],
  browserReference = path.join(import.meta.dirname, "browser.ts")
) {
  prepareOracle(directory, probes, command);
  const run = command(referenceNode, [...nodeOptions, "oracle-run.js"], directory);
  if (!run.ok) {
    throw Error(`Reference runtime failed: ${run.stderr}`);
  }
  const results: Record<string, string> = JSON.parse(run.stdout);
  const pages: Record<string, string> = {};
  const browser = probes.programs
    .filter((p) => p.browser || p.portableBrowserReference)
    .map(({ id, secureContext, portableBrowserReference, securePage, browser }) => {
      if (portableBrowserReference && (!securePage || browser)) {
        throw Error(`Dual references require a Node probe with a secure page: ${id}`);
      }
      return { id, secureContext: secureContext || portableBrowserReference };
    });
  // Bound each browser process independently as the library grows. Each
  // example still receives its own frame, print sink and module instance.
  // Secure examples each start a new browser context and loopback server.
  // Bound those separately from cheap frames on the shared blank page.
  for (let start = 0; start < browser.length;) {
    let end = start;
    let contexts = 0;
    while (end < browser.length && end - start < 128 && contexts < 16) {
      if (browser[end++].secureContext) {
        contexts++;
      }
    }
    const batch = browser.slice(start, end);
    start = end;
    fs.writeFileSync(path.join(directory, "browser.json"), JSON.stringify(batch));
    const page = command(process.execPath, [browserReference], directory);
    if (!page.ok) {
      throw Error(`Browser reference failed: ${page.stderr}`);
    }
    Object.assign(pages, JSON.parse(page.stdout));
  }
  const observations: Record<string, Observation> = {};
  for (const { id, expected, browser, portableBrowserReference } of probes.programs) {
    const output = browser ? pages[id] : results[id];
    if (typeof output !== "string" || (expected !== undefined && output !== expected)) {
      throw Error(`Invalid oracle expectation for ${id}: ${output} != ${expected}`);
    }
    if (portableBrowserReference && typeof pages[id] !== "string") {
      throw Error(`Missing Chromium observation for ${id}`);
    }
    observations[id] = portableBrowserReference
      ? { node: output, chromium: pages[id] }
      : output;
  }
  return observations;
}
