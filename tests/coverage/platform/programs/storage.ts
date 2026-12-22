import { documents } from "ziran/storage/documents";
import { setTimeout as delay } from "ziran/process/timers-promises.c";
import { check } from "./harness.ts";

const TURNS = 20000;

async function wait(ready: () => boolean): Promise<boolean> {
  for (let turn = 0; !ready() && turn < TURNS; turn += 1) {
    await delay(1);
  }

  return ready();
}

export async function run(): Promise<void> {
  const store = documents("platform-storage");
  const opened = await wait(() => store.ready() || store.failed());
  const bytes: number[] = [];

  for (let i = 0; i < 300; i += 1) {
    bytes.push((i * 37 + 11) % 256);
  }

  const missing = store.readBytes("absent-bytes");
  check(
    "storage-bytes-missing",
    opened &&
      missing.ok &&
      missing.missing &&
      missing.bytes !== undefined &&
      missing.bytes.length === 0,
    "a missing byte document reads as missing with no bytes"
  );

  const write = store.writeBytes("probe-bytes", bytes);
  const settled =
    write !== undefined && (await wait(() => write.done() || write.failed()));
  const back = store.readBytes("probe-bytes");
  let same =
    settled &&
    write !== undefined &&
    write.done() &&
    back.ok &&
    !back.missing &&
    back.bytes !== undefined &&
    back.bytes.length === bytes.length;

  for (let i = 0; same && back.bytes !== undefined && i < bytes.length; i += 1) {
    same = back.bytes[i] === bytes[i];
  }

  check(
    "storage-bytes-roundtrip",
    same,
    "a durable byte document reads back the exact bytes"
  );

  const text = store.read("probe-bytes");
  check(
    "storage-bytes-text-format",
    text.ok && text.text.length === 600 && text.text.slice(0, 6) === "0b3055",
    "byte documents keep the lowercase hexadecimal document format"
  );

  const plain = store.write("probe-text", "not bytes");
  const written =
    plain !== undefined && (await wait(() => plain.done() || plain.failed()));
  const other = store.readBytes("probe-text");
  check(
    "storage-bytes-invalid",
    store.writeBytes("probe-invalid", [1, 256]) === undefined &&
      written &&
      other.ok &&
      !other.missing &&
      other.bytes === undefined,
    "invalid bytes are refused and text documents expose no bytes"
  );

  const names = ["probe-version", "probe-absent"];
  const before = store.version?.(names);
  const first = store.write("probe-version", "one");
  const saved =
    first !== undefined && (await wait(() => first.done() || first.failed()));
  const after = store.version?.(names);
  const idle = store.version?.(names);
  const second = store.write("probe-version", "two");
  const pending = store.version?.(names);
  const replaced =
    second !== undefined && (await wait(() => second.done() || second.failed()));
  const settledVersion = store.version?.(names);
  const removal = store.remove("probe-version");
  const removed =
    removal !== undefined && (await wait(() => removal.done() || removal.failed()));
  check(
    "storage-version",
    before !== undefined &&
      saved &&
      after !== undefined &&
      after !== before &&
      idle === after &&
      pending !== after &&
      replaced &&
      settledVersion !== after &&
      removed &&
      store.version?.(names) !== settledVersion,
    "the version changes with each write and stays the same between them"
  );
}
