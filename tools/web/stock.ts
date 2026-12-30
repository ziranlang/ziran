// Produce relocatable SDK packs. Only this SDK production step uses Node,
// esbuild and the C toolchain. The C driver checks and fits the raw payloads.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { createHash } from "node:crypto";
import { gunzipSync } from "node:zlib";
import { fileURLToPath } from "node:url";
import { writeShell } from "./build.ts";
import { address, buildEngines, staleInput } from "./engines.ts";

const root = fileURLToPath(new URL("../../", import.meta.url));
const hash = (data: Buffer) => createHash("sha256").update(data).digest("hex");

function chunk(bytes: Buffer) {
  const n = [];
  let length = bytes.length;
  while (length >= 128) {
    n.push(128 | (length & 127));
    length >>>= 7;
  }
  return Buffer.concat([Buffer.from([...n, length]), bytes]);
}

function pack(directory: string, name: string, files: string[], payload: Buffer[]) {
  const inputs = [...new Set(files)].sort().map((file) => {
    const relative = path.relative(root, file).split(path.sep).join("/");
    if (!relative || relative.startsWith("../") || path.isAbsolute(relative)) {
      throw Error(`External stock input ${file}`);
    }
    return Buffer.concat([
      chunk(Buffer.from(relative)),
      Buffer.from(hash(fs.readFileSync(file)))
    ]);
  });
  const body = Buffer.concat([
    chunk(Buffer.from(`zx-web-v1/${name}`)),
    ...inputs,
    Buffer.from([0]),
    ...payload.map(chunk)
  ]);
  const target = path.join(directory, name + ".pack");
  const temp = `${target}.${process.pid}.tmp`;
  try {
    fs.writeFileSync(temp, Buffer.concat([Buffer.from(hash(body)), body]));
    fs.renameSync(temp, target);
  } finally {
    fs.rmSync(temp, { force: true });
  }
}

export async function buildStock(directory: string, names?: string[]) {
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "zx-stock-"));
  try {
    const record = buildEngines(root, scratch, false, names);
    fs.mkdirSync(directory, { recursive: true });
    const generators = [
      "tools/web/stock.ts",
      "tools/web/build.ts",
      "tools/web/services.ts",
      "src/platform/web/execution.ts",
      "package-lock.json"
    ].map((file) => path.join(root, file));
    for (const view of [false, true]) {
      if (
        !Object.keys(record.engines).some((n) =>
          n.startsWith(view ? "view" : "console")
        )
      ) {
        continue;
      }
      for (const locale of [false, true]) {
        const inputs = new Set<string>();
        await writeShell(scratch, view ? 123456789 : -1, locale, inputs);
        const js = fs.readFileSync(path.join(scratch, "main.js"));
        const marker = Buffer.from("123456789");
        const at = view ? js.indexOf(marker) : js.length;
        if (view && (at < 0 || js.lastIndexOf(marker) !== at)) {
          throw Error("Ambiguous shell view index");
        }
        pack(
          directory,
          `shell-${view ? "view" : "console"}${locale ? "-locale" : ""}`,
          [...generators, ...inputs],
          [
            fs.readFileSync(path.join(scratch, "index.html")),
            js.subarray(0, at),
            js.subarray(at + (view ? marker.length : 0))
          ]
        );
      }
    }
    for (const name of Object.keys(record.engines)) {
      const reason = staleInput(root, record, name);
      if (reason) {
        throw Error(reason);
      }
      const payload = ["native-module.mjs", "native-module.wasm"].map((file) => {
        const data = gunzipSync(
          fs.readFileSync(path.join(scratch, address(record, name, file)))
        );
        if (hash(data) !== record.engines[name][file]) {
          throw Error(`Corrupt ${name} ${file}`);
        }
        return data;
      });
      if (!WebAssembly.validate(payload[1])) {
        throw Error(`Invalid Wasm for ${name}`);
      }
      pack(
        directory,
        name,
        record.variants![name].inputs.map((file) => path.join(root, file)),
        payload
      );
    }
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}

if (
  process.argv[1] &&
  path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)
) {
  if (process.argv.length !== 3) {
    throw Error("Usage: stock.ts DIRECTORY");
  }
  await buildStock(path.resolve(process.argv[2]));
}
