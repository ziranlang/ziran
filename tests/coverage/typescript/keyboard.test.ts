import assert from "node:assert/strict";
import { execFileSync, spawnSync } from "node:child_process";
import { once } from "node:events";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import test from "node:test";
import { Worker } from "node:worker_threads";
import { freezeApiWorker } from "../javascript/api-worker.ts";
import { withKeyboard } from "./programs.ts";

test("keyboard workers own their FIFOs through keydown, failure and timeout", async (t) => {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "keyboard-"));
  t.after(() => fs.rmSync(directory, { recursive: true, force: true }));
  const frozen = freezeApiWorker(
    path.resolve(import.meta.dirname, "../../.."),
    directory
  );
  async function exercise(entry: string | URL, name: string) {
    const input = path.join(directory, name);
    execFileSync("mkfifo", [input]);
    const server = new Worker(entry, { workerData: { keyboard: true }, stderr: true });
    let stderr = "";
    server.stderr.on("data", (chunk) => (stderr += chunk));
    try {
      const [address] = await once(server, "message");
      const post = async (action: string) => {
        const response = await fetch(address + "probe/" + action, { method: "POST" });
        await response.text();
        return response.status;
      };
      const { O_RDONLY, O_NONBLOCK } = fs.constants;
      const buffer = Buffer.alloc(32);
      // A nonblocking read after the last writer closes returns EOF. A leaked
      // writer would give EAGAIN instead, without hanging the test.
      for (const timeout of [false, true]) {
        const reader = fs.openSync(input, O_RDONLY | O_NONBLOCK);
        try {
          await assert.rejects(
            withKeyboard(server, input, () => {
              if (!timeout) {
                throw Error("early exit");
              }
              const result = spawnSync("sleep", ["10"], { timeout: 50 });
              throw result.error;
            }),
            timeout ? { code: "ETIMEDOUT" } : /early exit/
          );
          assert.equal(fs.readSync(reader, buffer), 0);
          assert.equal(await post("keydown"), 501);
        } finally {
          fs.closeSync(reader);
        }
      }
      for (let i = 0; i < 4; i++) {
        await withKeyboard(server, input, async () => {
          const reader = fs.openSync(input, O_RDONLY | O_NONBLOCK);
          try {
            assert.equal(await post("unsupported"), 501);
            assert.equal(await post("keydown"), 204);
            const size = fs.readSync(reader, buffer);
            assert.equal(buffer.toString("utf8", 0, size), "key a\n");
            assert.equal(fs.readSync(reader, buffer), 0);
            assert.equal(await post("keydown"), 501);
          } finally {
            fs.closeSync(reader);
          }
        });
      }
    } finally {
      await server.terminate();
    }
    assert.equal(stderr, "");
  }
  await Promise.all([
    exercise(new URL("./programs.ts", import.meta.url), "source"),
    exercise(frozen, "frozen")
  ]);
});
