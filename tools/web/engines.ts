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
import { webTools } from "./host-cache.ts";
import {
  buildNatives,
  emscriptenCompiler,
  type NativeBuild,
  PreviewInputs,
  webViewLibraries,
  webViewSources
} from "./natives.ts";

interface Variant {
  inputs: string[];
  tool: string;
  fingerprint: string;
}

interface Record {
  format?: 2;
  variants?: { [name: string]: Variant };
  emcc: string;
  sources: { [file: string]: string };
  engines: { [name: string]: { [file: string]: string } };
}

const kinds: { [name: string]: string[] } = {
  console: ["c-executor"],
  "console-async": ["c-executor", "async"],
  view: ["c-executor", "webgl2", "view"],
  "view-async": ["c-executor", "async", "webgl2", "view"]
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

export function engineParts(root: string, name: string): NativeBuild {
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

function fingerprint(record: Record, name: string) {
  if (!record.variants) {
    // The published unversioned record uses one insertion-ordered map.
    return sha256(JSON.stringify([record.emcc, record.sources]));
  }
  const { inputs, tool } = record.variants[name];
  const selected = Object.fromEntries(
    inputs.map((source) => [source, record.sources[source]])
  );
  return sha256(
    JSON.stringify([2, record.emcc, name, tool, selected, record.engines[name]])
  );
}

export function address(record: Record, name: string, file: string) {
  return `api/packages/ziran/generic/web-engine/${fingerprint(record, name)}/${name}${path.extname(file)}.gz`;
}

const required = [
  "src/platform/web/native.c",
  ...["engines", "natives", "host-cache", "parts", "zoneinfo"].map(
    (file) => `tools/web/${file}.ts`
  )
];
const digest = (value: unknown) =>
  typeof value === "string" && /^[0-9a-f]{64}$/.test(value);

// Check manifest integrity before using any path or cache key. Only read the
// selected variant's files from disk. Legacy engines require the entire union.
export function engineInputs(record: Record, name: string) {
  const invalid = () => Error(`Invalid web engine record for ${name}`);
  const legacy = record.format === undefined && record.variants === undefined;
  if (
    !record.emcc ||
    typeof record.emcc !== "string" ||
    !record.sources ||
    !files.every((file) => digest(record.engines?.[name]?.[file])) ||
    Object.keys(record.engines[name]).length !== files.length
  ) {
    throw invalid();
  }
  const variant = record.variants?.[name];
  const inputs = legacy ? Object.keys(record.sources) : variant?.inputs;
  if (
    !Array.isArray(inputs) ||
    !inputs.length ||
    inputs.some(
      (source, i) =>
        typeof source !== "string" ||
        source.includes("\\") ||
        source.split("/").some((part) => !part || part === "." || part === "..") ||
        !digest(record.sources[source]) ||
        (i > 0 && !legacy && inputs[i - 1] >= source)
    )
  ) {
    throw invalid();
  }
  if (
    !legacy &&
    (record.format !== 2 ||
      !variant ||
      !digest(variant.tool) ||
      !required.every((file) => inputs.includes(file)) ||
      variant.fingerprint !== fingerprint(record, name))
  ) {
    throw invalid();
  }
  return inputs;
}

export function staleInput(root: string, record: Record, name: string) {
  for (const source of engineInputs(record, name)) {
    const current = path.join(root, source);
    if (!fs.statSync(current, { throwIfNoEntry: false })?.isFile()) {
      return `Web engine input ${source} is missing`;
    }
    if (sourceHash(current) !== record.sources[source]) {
      return `The finished web engines were made before ${source} changed`;
    }
  }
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

// An installed SDK can carry the exact package tree emitted by buildEngines.
// Once present it is authoritative, including when the cache contains a good
// copy. Never repair an incomplete SDK by reaching out to the registry.
function bundledEngine(
  directory: string,
  record: Record,
  name: string,
  file: string,
  inputs?: Set<string>
) {
  const packed = path.join(directory, address(record, name, file));
  if (!fs.statSync(packed, { throwIfNoEntry: false })?.isFile()) {
    throw Error(`Missing bundled web engine file: ${packed}`);
  }
  let bytes: Buffer;
  try {
    bytes = gunzipSync(fs.readFileSync(packed));
  } catch (error) {
    throw Error(
      `Cannot unpack bundled web engine ${packed}: ${(error as Error).message}`
    );
  }
  if (sha256(bytes) !== record.engines[name][file]) {
    throw Error(`Bundled web engine does not match the SDK: ${packed}`);
  }
  inputs?.add(packed);
  return bytes;
}

/** Returns a checked engine file, downloading it on first use. */
function engineFile(record: Record, name: string, file: string) {
  const hash = record.engines[name][file];
  const engines = path.join(webTools(), "engines");
  const cache = path.join(engines, name);
  const cached = path.join(cache, file);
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
    // The next SDK can have other engines.
    for (const old of fs.readdirSync(engines)) {
      if (!record.engines[old]) {
        fs.rmSync(path.join(engines, old), { recursive: true, force: true });
      }
    }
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
  const name = engineName(root, natives);
  if (!name) {
    return "This program links C code of its own into the web engine";
  }
  const file = path.join(root, recordFile);
  const directory = path.join(root, "tools/web/engines");
  const bundled = fs.existsSync(directory);
  if (!fs.existsSync(file)) {
    if (bundled) {
      throw Error(`Missing bundled web engine record: ${file}`);
    }
    return "This SDK has no finished web engines";
  }
  const record: Record = JSON.parse(fs.readFileSync(file, "utf8"));
  const reason = staleInput(root, record, name);
  if (reason) {
    if (bundled) {
      throw Error(reason);
    }
    return reason;
  }
  const contents = files.map((item) =>
    bundled
      ? bundledEngine(directory, record, name, item, inputs)
      : engineFile(record, name, item)
  );
  files.forEach((item, i) => fs.writeFileSync(path.join(output, item), contents[i]));
  if (inputs) {
    inputs.add(file);
    for (const source of engineInputs(record, name)) {
      inputs.add(path.join(root, source));
    }
  }
}

/** The path of a source in the SDK, also if a link there leads elsewhere. */
export function sourcePath(root: string, file: string) {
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

export function buildEngines(
  root: string,
  directory: string,
  legacy = false,
  names = Object.keys(features),
  raw?: {
    preview: boolean;
    assets?: boolean;
    receive(name: string, glue: Buffer, wasm: Buffer): void;
  }
): Record {
  for (const key of ["EMCC_CFLAGS", "CPATH", "C_INCLUDE_PATH", "ZIRAN_WEB_ASSETS"]) {
    if (process.env[key] !== undefined) {
      throw Error(`Unset ${key} before building stock web engines`);
    }
  }
  process.env.ZIRAN_WEB_ENGINE = "build";
  if (raw?.preview) {
    process.env.ZIRAN_WEB_PREVIEW = "1";
  } else {
    delete process.env.ZIRAN_WEB_PREVIEW;
  }
  const record: Record = {
    ...(legacy ? {} : { format: 2 as const, variants: {} }),
    emcc: emscriptenCompiler().version.split("\n")[0],
    sources: {},
    engines: {}
  };

  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "web-engines-"));
  try {
    for (const name of names) {
      const output = path.join(scratch, name);
      fs.mkdirSync(output);
      const inputs = new PreviewInputs();
      const parts = engineParts(root, name);
      if (raw?.assets) {
        parts.features = [...features[name], "command-files"];
      }
      buildNatives(root, output, parts, inputs);
      if (!legacy) {
        inputs.add(fileURLToPath(import.meta.url));
      }
      const used = new Set<string>();
      for (const file of inputs) {
        if (!inputs.tools.has(file) && fs.statSync(file).isFile()) {
          const source = sourcePath(root, file);
          const hash = sourceHash(file);
          if (record.sources[source] && record.sources[source] !== hash) {
            throw Error(`Engine input changed during build: ${source}`);
          }
          record.sources[source] = hash;
          used.add(source);
        }
      }
      record.engines[name] = Object.fromEntries(
        files.map((file) => [file, sha256(fs.readFileSync(path.join(output, file)))])
      );
      if (record.variants) {
        // Stock flags and generated registration code are defined by the
        // hashed generators and feature list. Keep local tool paths private.
        const tools = [...inputs.tools]
          .map((file) => [path.basename(file), sha256(fs.readFileSync(file))])
          .sort();
        const tool = sha256(JSON.stringify([parts.features, tools]));
        const variant = (record.variants[name] = {
          inputs: [...used].sort(),
          tool,
          fingerprint: ""
        });
        variant.fingerprint = fingerprint(record, name);
        engineInputs(record, name);
      }
    }
    record.sources = Object.fromEntries(
      Object.keys(record.sources)
        .sort()
        .map((source) => [source, record.sources[source]])
    );
    for (const name of names) {
      if (raw) {
        const read = (file: string) => fs.readFileSync(path.join(scratch, name, file));
        raw.receive(name, read("native-module.mjs"), read("native-module.wasm"));
        continue;
      }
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
  const file = path.join(root, recordFile);
  const legacy =
    mode === "--build" &&
    fs.existsSync(file) &&
    JSON.parse(fs.readFileSync(file, "utf8")).format === undefined;
  const record = buildEngines(root, path.resolve(directory), legacy);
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
