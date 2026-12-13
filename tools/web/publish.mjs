import fs from "node:fs";
import { createHash } from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("../../", import.meta.url));
const sdkHost = path.resolve(
  root,
  process.env.BUILD_DIR || "build",
  "ziran-preview.pack"
);

// The editor always requests the index stem. Resolve its references once
// while preparing the SDK, using the same rules as a regular web build.
function webFiles(files, entry) {
  const names = new Map();
  for (const file of files) {
    const suffix =
      file === "index.html"
        ? ".html"
        : file === "main.js"
          ? ".js"
          : file === "native-module.wasm"
            ? ".wasm"
            : file === "app.zx"
              ? "-web.zx"
              : `-${file}`;
    names.set(file, entry + suffix);
  }
  const escaped = files.map((file) => file.replace(/[.*+?^${}()|[\]\\]/g, "\\$&"));
  const references = new RegExp(`(?<![\\w.-])(?:${escaped.join("|")})(?![\\w.-])`, "g");
  function rewrite(file, data) {
    if (!/\.(?:js|mjs|html)$/.test(file)) {
      return false;
    }
    return Buffer.from(
      data()
        .toString("utf8")
        .replace(references, (value) => names.get(value))
    );
  }
  function writeText(file, source, destination) {
    const text = rewrite(file, () => fs.readFileSync(source));
    if (!text) {
      return false;
    }
    fs.writeFileSync(destination, text);
    return true;
  }
  return { names, rewrite, writeText };
}

/* Compile in the project cache, then publish only final entry-owned files. */
function publishWeb(staging, output, host) {
  const directory = path.dirname(output);
  const files = host ? ["app.zx", ...fs.readdirSync(host)] : fs.readdirSync(staging);
  const { names, writeText } = webFiles(files, path.basename(output));
  const cache = path.join(path.dirname(path.dirname(staging)), "web-artifacts");
  const key = createHash("sha256").update(path.resolve(output)).digest("hex");
  const manifest = path.join(cache, `${key}.json`);
  const previous = fs.existsSync(manifest)
    ? JSON.parse(fs.readFileSync(manifest, "utf8"))
    : [];
  fs.mkdirSync(directory, { recursive: true });
  for (const [file, name] of names) {
    const source = path.join(host && file !== "app.zx" ? host : staging, file);
    if (!fs.statSync(source).isFile()) {
      throw Error(`web artifact must be a file: ${file}`);
    }
    const destination = path.join(directory, name);
    if (!writeText(file, source, destination)) {
      fs.copyFileSync(source, destination);
    }
  }
  for (const name of previous) {
    if (path.basename(name) !== name) {
      throw Error("invalid web artifact record");
    }
    if (![...names.values()].includes(name)) {
      fs.rmSync(path.join(directory, name), { force: true });
    }
  }
  fs.mkdirSync(cache, { recursive: true });
  fs.writeFileSync(manifest, JSON.stringify([...names.values()]));
  names.delete("app.zx");
  return [...names.values()].map((name) => path.join(directory, name));
}

// Both the SDK-wide host and each editor output use the compiler's stat
// record format. A changed input must still be visible on the next build.
function stamps(files, started, generated) {
  const rows = [];
  for (const file of files) {
    const stat = fs.statSync(file, { bigint: true, throwIfNoEntry: false });
    if (
      !stat ||
      file.includes("\n") ||
      (started &&
        stat.ctimeMs >= BigInt(started) &&
        generated.get(file) !== stat.ctimeNs)
    ) {
      if (started && process.env.ZIRAN_WEB_PREVIEW === "prepare") {
        console.error(`Preview input changed during preparation: ${file}`);
      }
      return null;
    }
    rows.push(`${stat.ctimeNs} ${stat.size} ${path.resolve(file)}\n`);
  }
  return rows.join("");
}

function recordPreview(record, inputs, outputs) {
  const files = stamps(outputs);
  if (files !== null) {
    const temporary = `${record}.${process.pid}`;
    fs.writeFileSync(temporary, inputs + files + "end\n");
    fs.renameSync(temporary, record);
  }
}

// A browser edit can also change the timestamp of a C include directory.
// Compare the names in those directories and the contents of native inputs
// separately from the JavaScript bundle before deciding to run Emscripten.
function nativeDigest(sources) {
  const hash = createHash("sha256");
  for (const file of sources) {
    const stat = fs.statSync(file, { throwIfNoEntry: false });
    if (!stat) {
      return null;
    }
    hash.update(file).update("\0");
    if (stat.isDirectory()) {
      const entries = fs
        .readdirSync(file, { withFileTypes: true })
        .filter((entry) => entry.isDirectory() || /\.(h|inc|def)$/.test(entry.name))
        .map((entry) => entry.name)
        .sort();
      hash.update(JSON.stringify(entries));
    } else {
      hash.update(fs.readFileSync(file));
    }
    hash.update("\0");
  }
  return hash.digest("hex");
}

// Keep the optimized host with the SDK, independent of XDG_CACHE_HOME. Its
// key includes the provider graph, compiler and Node executable. The codec
// archives are build intermediates. Their build scripts remain inputs.
function packHost(host, staging, inputs, started) {
  const sources = [...inputs].filter((file) => !inputs.generated.has(file));
  const rows = stamps(sources, started, inputs.generated);
  if (!rows) {
    return false;
  }
  // The C driver reads the stat record and editor plan directly. The second
  // JSON line describes the original filenames for custom output stems. Both
  // plans reference the same payload, so the Wasm module occurs only once.
  const { names, rewrite } = webFiles(fs.readdirSync(staging), "index");
  const editor = { manifest: JSON.stringify([...names.values()]), files: {} };
  const artifacts = [],
    chunks = [];
  let offset = 0;
  function append(data) {
    const position = offset;
    chunks.push(data);
    offset += data.length;
    return position;
  }
  for (const [file, name] of names) {
    if (file === "app.zx") {
      continue;
    }
    const source = path.join(staging, file);
    const mode = fs.statSync(source).mode & 0o777;
    const raw = fs.readFileSync(source);
    const position = append(raw);
    artifacts.push([file, mode, position, raw.length]);
    const text = rewrite(file, () => raw);
    editor.files[name] = text
      ? `${append(text)} ${text.length} -1`
      : `${position} ${raw.length} ${mode}`;
  }
  const native = inputs.native;
  if (native) {
    native.digest = nativeDigest(native.sources);
    if (!native.digest || stamps(sources) !== rows) {
      return false;
    }
  }
  const metadata = JSON.stringify({ sources, artifacts, native });
  const bytes = Buffer.concat([
    Buffer.from(`${rows}end\n${JSON.stringify(editor)}\n${metadata}\n`),
    ...chunks
  ]);
  const key = Buffer.from(path.basename(host));
  const digest = Buffer.from(
    createHash("sha256").update(key).update(bytes).digest("hex")
  );
  const temporary = `${sdkHost}.${process.pid}`;
  try {
    fs.writeFileSync(temporary, Buffer.concat([key, digest, bytes]));
    fs.renameSync(temporary, sdkHost);
  } finally {
    fs.rmSync(temporary, { force: true });
  }
  return true;
}

function restoreHost(host, staging, reuse) {
  if (!fs.existsSync(sdkHost)) {
    return null;
  }
  const archive = fs.readFileSync(sdkHost);
  const key = Buffer.from(path.basename(host));
  if (!archive.subarray(0, key.length).equals(key)) {
    return null;
  }
  const bytes = archive.subarray(key.length + 64);
  const digest = Buffer.from(
    createHash("sha256").update(key).update(bytes).digest("hex")
  );
  if (!archive.subarray(key.length, key.length + 64).equals(digest)) {
    throw Error(`Preview SDK checksum mismatch: ${sdkHost}`);
  }
  const rowEnd = bytes.indexOf("\nend\n");
  const planEnd = bytes.indexOf(10, rowEnd + 5);
  const metaEnd = bytes.indexOf(10, planEnd + 1);
  if (rowEnd < 0 || planEnd < 0 || metaEnd < 0) {
    throw Error("Invalid preview SDK index");
  }
  const rows = bytes.toString("utf8", 0, rowEnd + 1);
  const { sources, artifacts, native } = JSON.parse(
    bytes.toString("utf8", planEnd + 1, metaEnd)
  );
  const payload = bytes.subarray(metaEnd + 1);
  const files = artifacts.map(([name, mode, offset, size]) => {
    if (
      !Number.isSafeInteger(offset) ||
      !Number.isSafeInteger(size) ||
      offset < 0 ||
      size < 0 ||
      offset + size > payload.length
    ) {
      throw Error("Invalid preview SDK artifact range");
    }
    return [name, mode, payload.subarray(offset, offset + size)];
  });
  if (stamps(sources) !== rows) {
    if (native && nativeDigest(native.sources) === native.digest) {
      reuse.prepared = { ...native, files };
    }
    return null;
  }
  for (const [name, mode, contents] of files) {
    if (path.basename(name) !== name || name.startsWith(".") || name === "app.zx") {
      throw Error("Invalid preview SDK artifact");
    }
    fs.writeFileSync(path.join(staging, name), contents, { mode, flag: "wx" });
  }
  return cacheHost(host, staging, rows, true);
}

function saveHost(host, staging, inputs, started) {
  for (const file of [
    "publish.mjs",
    "build.ts",
    "services.ts",
    "natives.ts",
    "host-cache.ts",
    "c-service.ts"
  ]) {
    inputs.add(path.join(root, "tools/web", file));
  }
  inputs.add(process.execPath);
  inputs.add(path.join(root, "package-lock.json"));
  inputs.add(path.join(root, "node_modules/esbuild/package.json"));
  const rows = stamps(inputs, started, inputs.generated);
  if (rows === null) {
    return null;
  }
  const prepare = process.env.ZIRAN_WEB_PREVIEW === "prepare";
  if (prepare && !packHost(host, staging, inputs, started)) {
    return null;
  }
  return cacheHost(host, staging, rows, prepare);
}

// Cache the unrenamed host before publication. The app image always comes
// from this invocation, even when two different games use the same host.
function cacheHost(host, staging, rows, optimized) {
  fs.rmSync(host, { recursive: true, force: true });
  fs.mkdirSync(host);
  const editor = host + ".editor";
  fs.rmSync(editor, { recursive: true, force: true });
  fs.mkdirSync(editor);
  const outputs = [editor];
  const { names, writeText } = webFiles(fs.readdirSync(staging), "index");
  const files = {};
  for (const [file, name] of names) {
    if (file === "app.zx") {
      continue;
    }
    const cached = path.join(host, file);
    fs.copyFileSync(path.join(staging, file), cached);
    outputs.push(cached);
    // Keep a single copy of large binaries. Only text references need rewriting.
    const ready = path.join(editor, name);
    if (writeText(file, cached, ready)) {
      files[name] = ready;
      outputs.push(ready);
    } else {
      files[name] = cached;
    }
  }
  const plan = path.join(editor, "files.json");
  const manifest = JSON.stringify([...names.values()]);
  fs.writeFileSync(plan, JSON.stringify({ manifest, files }));
  outputs.push(plan);
  if (optimized) {
    fs.writeFileSync(path.join(editor, "optimized"), "");
    outputs.push(sdkHost);
  }
  // Track directory changes as well as modifications to individual files.
  recordPreview(host + ".preview", rows, [host, ...outputs]);
  return rows;
}

async function publish() {
  const [, , staging, output, directories, natives, record, host, current] =
    process.argv;
  if (!staging || !output || !directories || !natives) {
    throw Error(
      "usage: publish.mjs STAGING OUTPUT_STEM SERVICE_DIRECTORIES NATIVE_BUILD"
    );
  }
  const prepare = process.env.ZIRAN_WEB_PREVIEW === "prepare";
  const started = Date.now();
  const reuse = {};
  let rows = null;
  if (current) {
    // The driver validated every dependency and holds the host lock.
    rows = fs.readFileSync(host + ".preview", "utf8").replace(/end\n$/, "");
  } else if (host && !prepare) {
    rows = restoreHost(host, staging, reuse);
  }
  if (rows === null) {
    const { compileWeb } = await import("./build.ts");
    const { site, inputs } = await compileWeb(
      staging,
      output,
      directories,
      natives,
      !!record,
      reuse.prepared
    );
    if (site) {
      return;
    }
    if (inputs) {
      rows = saveHost(host, staging, inputs, started);
    }
  }
  if (prepare) {
    if (rows === null) {
      throw Error(
        "Preview host could not be cached. Check for changing inputs and rebuild."
      );
    }
    return;
  }
  const outputs = publishWeb(staging, output, current && host);
  if (rows !== null) {
    recordPreview(record, rows, outputs);
  }
}

try {
  await publish();
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
