// Web builds read ZX images through a small Wasm program. The SDK ships it
// finished in zx-reader.wasm, so web builds do not need Emscripten for it.
// zx-reader.json records every source file it was made from, and a reader that
// does not match its sources is never used.
//
//   node tools/web/reader.mjs          print the path of a reader to use
//   node tools/web/reader.mjs --inputs print the reader path and pack dependencies
//   node tools/web/reader.mjs --write  build the shipped reader and its record
//   node tools/web/reader.mjs --check  fail unless the shipped reader is current
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root =
  process.env.ZIRAN_ROOT ||
  path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const shipped = path.join(root, "tools/web/zx-reader.wasm");
const record = path.join(root, "tools/web/zx-reader.json");
// The compile options and the C files. Changing either makes a new reader.
const flags = "tools/web/reader.flags";
const command = "node tools/web/reader.mjs --write";

function sha256(bytes) {
  return createHash("sha256").update(bytes).digest("hex");
}

// Git may check text out with other line endings; the program is the same.
function sourceHash(name) {
  const text = fs.readFileSync(path.join(root, name), "latin1");
  return sha256(Buffer.from(text.replaceAll("\r\n", "\n"), "latin1"));
}

// Says why the shipped reader cannot be used, or nothing if it can.
function problem() {
  let recorded, bytes;
  try {
    recorded = JSON.parse(fs.readFileSync(record, "utf8"));
    bytes = fs.readFileSync(shipped);
  } catch (error) {
    return `The finished ZX image reader is missing or its record is damaged (${error.message})`;
  }
  if (sha256(bytes) !== recorded.sha256) {
    return `The finished ZX image reader ${shipped} is damaged`;
  }
  const sources = Object.entries(recorded.sources ?? {});
  if (!recorded.sources?.[flags]) {
    return `The record ${record} names no sources`;
  }
  for (const [name, hash] of sources) {
    if (!fs.existsSync(path.join(root, name)) || sourceHash(name) !== hash) {
      return `The finished ZX image reader was made before ${name} changed`;
    }
  }
}

function emcc() {
  const names = process.env.EMCC
    ? [process.env.EMCC]
    : ["emcc", path.join(os.homedir(), "emsdk/upstream/emscripten/emcc")];
  return names.find((name) => spawnSync(name, ["--version"]).status === 0);
}

// Builds with the ordinary make rule. `force` ignores an earlier result.
function build(reason, force = false) {
  const compiler = emcc();
  if (!compiler) {
    fail(
      `${reason}, and building it needs Emscripten, which was not found. ` +
        "Restore the files under tools/web, or set EMCC to the emcc executable."
    );
  }
  const file = path.resolve(root, process.env.BUILD_DIR || "build", "zx-reader.wasm");
  const { status, error } = spawnSync(
    "make",
    [
      "-s",
      ...(force ? ["-W", flags] : []),
      `BUILD_DIR=${path.dirname(file)}`,
      `EMCC=${compiler}`,
      file
    ],
    { cwd: root, stdio: ["ignore", "ignore", "inherit"] }
  );
  if (error || status !== 0) {
    fail(
      `${reason}, and building it failed: ${error?.message ?? `make exited with status ${status}`}`
    );
  }
  return { file, compiler };
}

function fail(message) {
  console.error(message);
  process.exit(1);
}

function readerSources(compiler) {
  const listed = spawnSync(compiler, [`@${flags}`, "-MM"], {
    cwd: root,
    encoding: "utf8"
  });
  if (listed.status !== 0) {
    fail(`Cannot list the sources of the ZX image reader: ${listed.stderr}`);
  }
  const names = listed.stdout
    .replaceAll("\\\n", " ")
    .split(/\s+/)
    .filter((name) => name && !name.endsWith(":"));
  const sources = {};
  for (const name of [...new Set([flags, ...names])].sort()) {
    sources[name] = sourceHash(name);
  }
  return sources;
}

function write() {
  const { file, compiler } = build("The ZX image reader is being rebuilt", true);
  const sources = readerSources(compiler);
  const bytes = fs.readFileSync(file);
  const version = spawnSync(compiler, ["--version"], { encoding: "utf8" });
  const contents = {
    emcc: version.stdout.split("\n")[0],
    sha256: sha256(bytes),
    sources
  };
  for (const [target, data] of [
    [shipped, bytes],
    [record, JSON.stringify(contents, null, 2) + "\n"]
  ]) {
    fs.writeFileSync(`${target}.${process.pid}.tmp`, data);
    fs.renameSync(`${target}.${process.pid}.tmp`, target);
  }
  console.log(
    `${shipped}: ${bytes.length} bytes from ${Object.keys(sources).length} sources`
  );
}

const reason = problem();
if (process.argv[2] === "--inputs") {
  // Local reader output is embedded in the shell and need not travel with
  // the SDK. Record the actual include graph for this build instead.
  const local = reason ? build(reason) : undefined;
  const file = local?.file ?? shipped;
  const sources = local
    ? readerSources(local.compiler)
    : JSON.parse(fs.readFileSync(record, "utf8")).sources;
  const inputs = Object.keys(sources).map((name) => path.resolve(root, name));
  inputs.push(fileURLToPath(import.meta.url));
  if (!local) {
    inputs.push(record, shipped);
  }
  console.log(JSON.stringify({ file, inputs, sha256: sha256(fs.readFileSync(file)) }));
} else if (process.argv[2] === "--write") {
  write();
} else if (process.argv[2] === "--check") {
  if (reason) {
    fail(`${reason}. Run ${command} and commit both files.`);
  }
  // Another Emscripten version makes other bytes, so the tests compare what
  // both readers do; the same version must repeat the file exactly.
  const compiler = emcc();
  const version =
    compiler &&
    spawnSync(compiler, ["--version"], { encoding: "utf8" }).stdout.split("\n")[0];
  if (compiler) {
    const { file } = build("The ZX image reader is being compared", true);
    const same = fs.readFileSync(file).equals(fs.readFileSync(shipped));
    if (!same && version === JSON.parse(fs.readFileSync(record, "utf8")).emcc) {
      fail(
        `${shipped} is not what its sources give. Run ${command} and commit both files.`
      );
    }
    console.log(file);
  } else {
    console.log(
      "The shipped ZX image reader matches its sources; no Emscripten to rebuild it"
    );
  }
} else {
  console.log(reason ? build(reason).file : shipped);
}
