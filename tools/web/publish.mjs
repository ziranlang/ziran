import fs from "node:fs";
import { createHash } from "node:crypto";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("../../", import.meta.url));

/* Compile in the project cache, then publish only final entry-owned files. */
function publishWeb(staging, output, host) {
  const directory = path.dirname(output);
  const entry = path.basename(output);
  const files = host ? ["app.zx", ...fs.readdirSync(host)] : fs.readdirSync(staging);
  const sourceFile = (name) =>
    path.join(host && name !== "app.zx" ? host : staging, name);
  const names = new Map();
  for (const file of files) {
    if (!fs.statSync(sourceFile(file)).isFile()) {
      throw Error(`web artifact must be a file: ${file}`);
    }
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
  const cache = path.join(path.dirname(path.dirname(staging)), "web-artifacts");
  const key = createHash("sha256").update(path.resolve(output)).digest("hex");
  const manifest = path.join(cache, `${key}.json`);
  const previous = fs.existsSync(manifest)
    ? JSON.parse(fs.readFileSync(manifest, "utf8"))
    : [];
  fs.mkdirSync(directory, { recursive: true });
  for (const [file, name] of names) {
    const source = sourceFile(file);
    const destination = path.join(directory, name);
    if (/\.(?:js|mjs|html)$/.test(file)) {
      const text = fs.readFileSync(source, "utf8");
      fs.writeFileSync(
        destination,
        text.replace(references, (value) => names.get(value))
      );
    } else {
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
    const stat = fs.statSync(file, { bigint: true });
    if (
      file.includes("\n") ||
      (started &&
        stat.ctimeMs >= BigInt(started) &&
        generated.get(file) !== stat.ctimeNs)
    ) {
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

// Cache the unrenamed host before publication. The app image always comes
// from this invocation, even when two different games use the same host.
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
  fs.rmSync(host, { recursive: true, force: true });
  fs.mkdirSync(host);
  const outputs = [];
  for (const file of fs.readdirSync(staging)) {
    if (file !== "app.zx") {
      const cached = path.join(host, file);
      fs.copyFileSync(path.join(staging, file), cached);
      outputs.push(cached);
    }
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
  if (prepare) {
    process.env.ZIRAN_WEB_PREVIEW = "1";
  }
  let rows = null;
  if (current) {
    // The driver validated every dependency and holds the host lock.
    rows = fs.readFileSync(host + ".preview", "utf8").replace(/end\n$/, "");
  } else {
    const started = Date.now();
    const { compileWeb } = await import("./build.ts");
    const { site, inputs } = await compileWeb(
      staging,
      output,
      directories,
      natives,
      !!record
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
