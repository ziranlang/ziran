import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import path from "node:path";
import test from "node:test";
import { compilerBuild } from "../compiler.ts";

const root = path.resolve(import.meta.dirname, "../../..");

test("audio worklet ports deliver queued constructor messages before replies", () => {
  const processor = `class Info extends AudioWorkletProcessor {
    constructor() {
      super();
      this.port.postMessage(sampleRate);
      this.port.postMessage('ready');
      this.port.onmessage = e => this.port.postMessage(e.data);
    }
    process() { return false; }
  }
  registerProcessor('info', Info);`;
  const dir = mkdtempSync(path.join(tmpdir(), "audio-worklet-"));
  try {
    const file = path.join(dir, "html-api.ts");
    writeFileSync(
      file,
      `import { print } from "ziran";
export function main() {
  const ctx = new OfflineAudioContext(1, 128, 48000);
  const blob = new Blob([${JSON.stringify(processor)}], {type:'text/javascript'});
  ctx.audioWorklet.addModule(URL.createObjectURL(blob)).then(() => {
    const node = new AudioWorkletNode(ctx, 'info');
    node.port.postMessage('ping');
    setTimeout(() => { node.port.onmessage = e => print(e.data); }, 0);
  });
}`
    );
    const output = execFileSync(
      path.join(compilerBuild, "ziran-compile"),
      ["run", file],
      {
        cwd: root,
        env: { ...process.env, ZIRAN_ROOT: root },
        encoding: "utf8",
        timeout: 60000
      }
    );
    assert.equal(output.replace(/\r?\n$/, ""), "48000\nready\nping");
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
});
