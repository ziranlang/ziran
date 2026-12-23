// The Wasm engines that web builds share. They contain nothing of the app, so a
// release builds each one once and a web build downloads it instead of
// compiling it with Emscripten. engines.json records the hashes of the files
// and of every source they were made from.
//
//   node --experimental-transform-types tools/web/engines.ts --write DIRECTORY
//     builds all engines into DIRECTORY for publication and records them
//   node --experimental-transform-types tools/web/engines.ts --build DIRECTORY
//     builds them again and fails unless they are the recorded ones
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { gunzipSync, gzipSync } from "node:zlib";
import {
  buildNatives,
  emscriptenCompiler,
  type NativeBuild,
  PreviewInputs,
  webViewLibraries,
  webViewSources
} from "./natives.ts";

interface Record {
  emcc: string;
  sources: { [file: string]: string };
  engines: { [name: string]: { [file: string]: string } };
}

const kinds: { [name: string]: string[] } = {
  console: [],
  "console-async": ["async"],
  view: ["webgl2", "view"],
  "view-async": ["async", "webgl2", "view"]
};
// Each once for programs with patterns and once, smaller, for those without.
const features: { [name: string]: string[] } = Object.fromEntries(
  Object.entries(kinds).flatMap(([name, parts]) => [
    [`${name}-patterns`, parts],
    [name, [...parts, "no-patterns"]]
  ])
);
const files = ["native-module.mjs", "native-module.wasm"];
const recordFile = "tools/web/engines.json";
const registry = "https://git.waozi.xyz";
// The registry refuses clients it does not know as browsers.
const userAgent =
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36";

function sha256(bytes: Uint8Array | string) {
  return createHash("sha256").update(bytes).digest("hex");
}

// Git may check text out with other line endings; the program is the same.
function sourceHash(file: string) {
  return sha256(
    Buffer.from(fs.readFileSync(file, "latin1").replaceAll("\r\n", "\n"), "latin1")
  );
}

function engineParts(root: string, name: string): NativeBuild {
  const view = features[name].includes("view");
  return {
    initializers: [],
    sources: view ? webViewSources(root) : [],
    includes: [],
    ports: [],
    features: features[name],
    libraries: view ? webViewLibraries(root) : []
  };
}

/** The shared engine with exactly these parts, if there is one. */
function engineName(root: string, natives: NativeBuild) {
  if (
    natives.files?.length ||
    process.env.EMCC_CFLAGS ||
    process.env.ZIRAN_WEB_ASSETS !== undefined
  ) {
    return;
  }
  const same = (a: string[] = [], b: string[] = []) =>
    JSON.stringify([...new Set(a)].sort()) === JSON.stringify([...new Set(b)].sort());
  return Object.keys(features).find((name) => {
    const parts = engineParts(root, name);
    return (
      ["initializers", "sources", "includes", "ports", "features", "libraries"] as const
    ).every((part) => same(natives[part], parts[part]));
  });
}

function fingerprint(record: Record) {
  return sha256(JSON.stringify([record.emcc, record.sources]));
}

function address(record: Record, name: string, file: string) {
  return `api/packages/ziran/generic/web-engine/${fingerprint(record)}/${name}${path.extname(file)}.gz`;
}

const choices =
  "Try again with a network connection, or install Emscripten and set " +
  "ZIRAN_WEB_ENGINE=build to compile the engine here.";

function download(url: string, target: string, name: string) {
  try {
    execFileSync(
      "curl",
      [
        ...[
          "-q",
          "--globoff",
          "-fsSL",
          "--proto",
          "=http,https",
          "--proto-redir",
          "=https"
        ],
        ...["--retry", "2", "--connect-timeout", "20"],
        ...["--speed-limit", "1024", "--speed-time", "30"],
        ...["--user-agent", userAgent, "--output", target, "--", url]
      ],
      { stdio: ["ignore", "ignore", "pipe"], encoding: "utf8" }
    );
  } catch (error) {
    const reason = String((error as { stderr?: string }).stderr || error).trim();
    throw Error(`Cannot download the ZX web engine ${name}: ${reason}. ${choices}`);
  }
}

/** Returns a checked engine file, downloading it on first use. */
function engineFile(record: Record, name: string, file: string) {
  const hash = record.engines[name][file];
  const cache = path.join(
    process.env.XDG_CACHE_HOME || path.join(os.homedir(), ".cache"),
    "ziran/web-engines"
  );
  const cached = path.join(cache, hash);
  if (fs.existsSync(cached)) {
    const bytes = fs.readFileSync(cached);
    if (sha256(bytes) === hash) {
      return bytes;
    }
  }
  const base = (process.env.ZIRAN_REGISTRY || registry).replace(/\/+$/, "");
  const url = `${base}/${address(record, name, file)}`;
  fs.mkdirSync(cache, { recursive: true });
  // Builds at the same time download separately. The file gets its name only
  // when it is complete and correct.
  const staging = fs.mkdtempSync(path.join(cache, "download-"));
  try {
    const packed = path.join(staging, "packed");
    download(url, packed, name);
    let bytes: Uint8Array;
    try {
      bytes = gunzipSync(fs.readFileSync(packed));
    } catch (error) {
      throw Error(
        `The download of the ZX web engine ${name} is damaged (${(error as Error).message}): ${url}. ${choices}`
      );
    }
    if (sha256(bytes) !== hash) {
      throw Error(
        `The downloaded ZX web engine ${name} is not the one this SDK expects: ${url}. ${choices}`
      );
    }
    const complete = path.join(staging, "complete");
    fs.writeFileSync(complete, bytes);
    fs.renameSync(complete, cached);
    return bytes;
  } finally {
    fs.rmSync(staging, { recursive: true, force: true });
  }
}

/**
 * Puts a finished engine into the output. Returns why there is none for this
 * program, so that the caller can compile one or name the reason.
 */
export function finishedEngine(
  root: string,
  output: string,
  natives: NativeBuild,
  inputs?: Set<string>
): string | undefined {
  if (process.env.ZIRAN_WEB_ENGINE === "build") {
    return "ZIRAN_WEB_ENGINE=build asks to compile the web engine";
  }
  if (process.env.ZIRAN_WEB_LIVE === "1") {
    return "ZIRAN_WEB_LIVE=1 asks for an engine that translates functions";
  }
  const name = engineName(root, natives);
  if (!name) {
    return "This program links C code of its own into the web engine";
  }
  const file = path.join(root, recordFile);
  if (!fs.existsSync(file)) {
    return "This SDK has no finished web engines";
  }
  const record: Record = JSON.parse(fs.readFileSync(file, "utf8"));
  const sources = Object.keys(record.sources).map((source) => path.join(root, source));
  for (const [source, hash] of Object.entries(record.sources)) {
    const current = path.join(root, source);
    if (!fs.existsSync(current) || sourceHash(current) !== hash) {
      return `The finished web engines were made before ${source} changed`;
    }
  }
  const contents = files.map((item) => engineFile(record, name, item));
  files.forEach((item, i) => fs.writeFileSync(path.join(output, item), contents[i]));
  for (const input of inputs ? [file, ...sources] : []) {
    inputs!.add(input);
  }
}

/** The path of a source in the SDK, also if a link there leads elsewhere. */
function sourcePath(root: string, file: string) {
  const within = (directory: string, target: string) => {
    const relative = path.relative(directory, target);
    return relative.startsWith("..") || path.isAbsolute(relative)
      ? undefined
      : relative;
  };
  let source = within(root, file);
  for (const folder of ["", "modules", "tools"]) {
    const parent = path.join(root, folder);
    for (const name of source === undefined ? fs.readdirSync(parent) : []) {
      const entry = path.join(parent, name);
      const inside = within(fs.realpathSync(entry), fs.realpathSync(file));
      if (inside !== undefined) {
        source = path.join(folder, name, inside);
      }
    }
  }
  if (source === undefined) {
    throw Error(`Cannot record a web engine source outside the SDK: ${file}`);
  }
  return source.split(path.sep).join("/");
}

function build(root: string, directory: string): Record {
  process.env.ZIRAN_WEB_ENGINE = "build";
  delete process.env.ZIRAN_WEB_PREVIEW;
  const record: Record = {
    emcc: emscriptenCompiler().version.split("\n")[0],
    sources: {},
    engines: {}
  };
  const used = new Set<string>();
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "web-engines-"));
  try {
    for (const name of Object.keys(features)) {
      const output = path.join(scratch, name);
      fs.mkdirSync(output);
      const inputs = new PreviewInputs();
      buildNatives(root, output, engineParts(root, name), inputs);
      for (const file of inputs) {
        if (!inputs.tools.has(file) && fs.statSync(file).isFile()) {
          used.add(sourcePath(root, file));
        }
      }
      record.engines[name] = Object.fromEntries(
        files.map((file) => [file, sha256(fs.readFileSync(path.join(output, file)))])
      );
    }
    for (const source of [...used].sort()) {
      record.sources[source] = sourceHash(path.join(root, source));
    }
    for (const name of Object.keys(features)) {
      for (const file of files) {
        const target = path.join(directory, address(record, name, file));
        fs.mkdirSync(path.dirname(target), { recursive: true });
        fs.writeFileSync(
          target,
          gzipSync(fs.readFileSync(path.join(scratch, name, file)), { level: 9 })
        );
      }
    }
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
  return record;
}

if (fs.realpathSync(process.argv[1] ?? ".") === fileURLToPath(import.meta.url)) {
  const root = path.resolve(path.dirname(process.argv[1]), "../..");
  const [mode, directory] = process.argv.slice(2);
  if (!["--write", "--build"].includes(mode) || !directory) {
    throw Error("Usage: engines.ts --write DIRECTORY | --build DIRECTORY");
  }
  const record = build(root, path.resolve(directory));
  const file = path.join(root, recordFile);
  const text = JSON.stringify(record, null, 2) + "\n";
  if (mode === "--write") {
    fs.writeFileSync(`${file}.${process.pid}.tmp`, text);
    fs.renameSync(`${file}.${process.pid}.tmp`, file);
  } else if (!fs.existsSync(file) || fs.readFileSync(file, "utf8") !== text) {
    throw Error(`The engines built here are not the ones that ${recordFile} records`);
  }
  console.log(
    `${Object.keys(record.engines).length} web engines from ${Object.keys(record.sources).length} sources in ${directory}`
  );
}
