// Builds that finish the same browser host at once share one cache folder. A
// build must get a complete host of its own version or build it itself.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { hostCache } from "../../tools/web/host-cache.ts";

const names = ["native-module.mjs", "native-module.wasm", "native-module.data"];
const [mode, scratch, worker] = process.argv.slice(2);
if (mode === "work") {
  // Both versions use the same folder, like a build before and after an edit.
  const version = String(Number(worker) % 2);
  const output = path.join(scratch, `output-${worker}`);
  const source = path.join(scratch, `source-${version}`);
  fs.mkdirSync(output);
  let restored = 0;
  for (let round = 0; round < 150; round++) {
    const cache = hostCache(path.join(scratch, "root"), output, "host", [source], []);
    if (cache.restore()) {
      restored++;
      for (const name of names) {
        const text = fs.readFileSync(path.join(output, name), "utf8");
        assert.equal(text, `${name} ${version}`.repeat(2000));
      }
    }
    for (const name of names) {
      fs.writeFileSync(path.join(output, name), `${name} ${version}`.repeat(2000));
    }
    cache.save(names, `zx: ${source}\n`);
  }
  console.log(restored);
} else {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "web-host-cache-"));
  try {
    fs.mkdirSync(path.join(directory, "root/src"), { recursive: true });
    fs.writeFileSync(path.join(directory, "source-0"), "0");
    fs.writeFileSync(path.join(directory, "source-1"), "1");
    const workers = [0, 1, 2, 3, 4, 5].map(
      (id) =>
        new Promise<number>((done, fail) => {
          const child = spawn(
            process.execPath,
            [
              "--experimental-transform-types",
              "--no-warnings",
              fileURLToPath(import.meta.url),
              "work",
              directory,
              String(id)
            ],
            { env: { ...process.env, XDG_CACHE_HOME: path.join(directory, "cache") } }
          );
          let out = "";
          let error = "";
          child.stdout.on("data", (data) => (out += data));
          child.stderr.on("data", (data) => (error += data));
          child.on("exit", (code) => (code ? fail(Error(error)) : done(Number(out))));
        })
    );
    // Let every build end before the folder goes away, then report the first error.
    await Promise.allSettled(workers);
    const restored = (await Promise.all(workers)).reduce(
      (sum, count) => sum + count,
      0
    );
    assert(restored > 0, "no build reused a host");
    const left = fs.readdirSync(path.join(directory, "cache/ziran/web-hosts"));
    assert.equal(left.length, 1, `unfinished folders stay behind: ${left}`);
    console.log(
      `PASS browser host cache: 6 builds at once, ${restored} complete hosts reused`
    );
  } finally {
    fs.rmSync(directory, { recursive: true, force: true });
  }
}
