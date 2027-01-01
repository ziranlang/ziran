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

// Both the SDK-wide host and each editor output use the compiler's stat
// record format. A changed input must still be visible on the next build.
function stamps(files, started, inputs) {
  const rows = [];
  for (const file of files) {
    const stat = fs.statSync(file, { bigint: true, throwIfNoEntry: false });
    if (
      !stat ||
      file.includes("\n") ||
      (started &&
        stat.ctimeMs >= BigInt(started) &&
        inputs.generated.get(file) !== stat.ctimeNs &&
        !(
          stat.isDirectory() &&
          inputs.includeDirectories.unchanged(file) &&
          fs.statSync(file, { bigint: true }).ctimeNs === stat.ctimeNs
        ))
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

function recordPreview(record, key, inputs, outputs) {
  const files = stamps(outputs);
  if (files !== null) {
    const temporary = `${record}.${process.pid}`;
    fs.writeFileSync(temporary, `${key}\n${inputs}${files}end\n`);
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

// Keep the optimized host with the SDK, for the first preview of any program. Its
// key identifies the provider graph and settings. Compiler executables and
// intermediate archives are needed only when producing a new pack.
function packHost(hostKey, staging, inputs, started, packKey) {
  const sources = [...inputs].filter(
    (file) => !inputs.generated.has(file) && !inputs.tools.has(file)
  );
  const rows = stamps(sources, started, inputs);
  if (!rows) {
    return false;
  }
  // The C driver publishes the same raw payload under any entry name.
  const artifacts = [],
    chunks = [];
  let offset = 0;
  for (const file of fs.readdirSync(staging)) {
    if (file === "app.zx") {
      continue;
    }
    const source = path.join(staging, file);
    const raw = fs.readFileSync(source);
    artifacts.push([file, fs.statSync(source).mode & 0o777, offset, raw.length]);
    chunks.push(raw);
    offset += raw.length;
  }
  const native = inputs.native;
  if (native) {
    native.digest = nativeDigest(native.sources);
    if (!native.digest || stamps(sources) !== rows) {
      return false;
    }
  }
  const metadata = JSON.stringify({
    sources,
    artifacts,
    native,
    toolKey: hostKey
  });
  const bytes = Buffer.concat([Buffer.from(`${rows}end\n${metadata}\n`), ...chunks]);
  const key = Buffer.from(packKey);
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

function restoreHost(host, hostKey, staging, reuse, packKey) {
  if (!fs.existsSync(sdkHost)) {
    return null;
  }
  const archive = fs.readFileSync(sdkHost);
  const key = Buffer.from(packKey);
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
  const metaEnd = bytes.indexOf(10, rowEnd + 5);
  if (rowEnd < 0 || metaEnd < 0) {
    throw Error("Invalid preview SDK index");
  }
  const rows = bytes.toString("utf8", 0, rowEnd + 1);
  const { sources, artifacts, native, toolKey } = JSON.parse(
    bytes.toString("utf8", rowEnd + 5, metaEnd)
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
    if (
      native &&
      toolKey === hostKey &&
      nativeDigest(native.sources) === native.digest
    ) {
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
  return cacheHost(host, hostKey, staging, rows, true);
}

function saveHost(host, hostKey, staging, inputs, started, packKey) {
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
  inputs.tools.add(process.execPath);
  inputs.add(process.execPath);
  inputs.add(path.join(root, "package-lock.json"));
  const bundler = path.join(root, "node_modules/esbuild/package.json");
  inputs.tools.add(bundler);
  inputs.add(bundler);
  const rows = stamps(inputs, started, inputs);
  if (rows === null) {
    return null;
  }
  const prepare = process.env.ZIRAN_WEB_PREVIEW === "prepare";
  if (prepare && !packHost(hostKey, staging, inputs, started, packKey)) {
    return null;
  }
  return cacheHost(host, hostKey, staging, rows, prepare);
}

// Keep the unrenamed host before publication. The app image always comes
// from this invocation.
function cacheHost(host, hostKey, staging, rows, optimized) {
  fs.rmSync(host, { recursive: true, force: true });
  fs.mkdirSync(host);
  const marker = host + ".optimized";
  fs.rmSync(marker, { force: true });
  const outputs = [];
  for (const file of fs.readdirSync(staging)) {
    if (file === "app.zx") {
      continue;
    }
    const cached = path.join(host, file);
    fs.copyFileSync(path.join(staging, file), cached);
    outputs.push(cached);
  }
  if (optimized) {
    fs.writeFileSync(marker, "");
    outputs.push(marker, sdkHost);
  }
  // Track directory changes as well as modifications to individual files.
  recordPreview(host + ".from", hostKey, rows, [host, ...outputs]);
  return rows;
}

async function publish() {
  const [
    ,
    ,
    mode,
    staging,
    output,
    directories,
    natives,
    folder,
    project,
    hostKey,
    packKey
  ] = process.argv;
  const host = path.join(folder ?? "", "preview");
  const engine = mode === "--stage-fit";
  if (
    (!engine && mode !== "--stage") ||
    !staging ||
    !output ||
    !directories ||
    !natives ||
    !project
  ) {
    throw Error(
      "usage: publish.mjs --stage STAGING OUTPUT_STEM SERVICE_DIRECTORIES NATIVE_BUILD " +
        "FOLDER PROJECT [PREVIEW_KEY PACK_KEY]"
    );
  }
  const prepare = process.env.ZIRAN_WEB_PREVIEW === "prepare";
  const started = Date.now();
  const reuse = {};
  let rows = null;
  if (hostKey && !prepare) {
    rows = restoreHost(host, hostKey, staging, reuse, packKey);
  }
  if (rows === null) {
    const { compileWeb } = await import("./build.ts");
    const { site, inputs } = await compileWeb(
      staging,
      output,
      directories,
      natives,
      !!hostKey,
      { folder, project },
      reuse.prepared,
      engine
    );
    if (site) {
      return;
    }
    if (inputs) {
      rows = saveHost(host, hostKey, staging, inputs, started, packKey);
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
}

try {
  await publish();
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}
