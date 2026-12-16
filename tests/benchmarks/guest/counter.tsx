import type { Element } from "ziran";
import { service } from "ziran";

const broker = service("counter");
let rounds = 0;
let state = 17;

function update(word: number): number {
  for (let i = 0; i < 12000; i++) {
    word = ((word << 5) ^ (word >>> 3) ^ i) >>> 0;
  }
  return word;
}

function visit(depth: number): number {
  if (depth === 0) {
    return update(state + rounds);
  }
  return visit(depth - 1);
}

// Suspending inside the guest must not keep the host or a later instance alive.
let waiting = false;

async function suspend(): Promise<void> {
  waiting = true;
  await new Promise<void>(() => {});
  throw new Error("unexpected resume");
}

let current = visit;

function advance(): void {
  if (rounds === 12) {
    suspend();
    if (!waiting) {
      throw new Error("missing task");
    }
  }
  if (rounds === 120) {
    current = (depth: number) => visit(depth);
  }
  state = current(2);
  rounds++;
  broker(String(rounds) + "/" + String(state));
  if (rounds % 17 === 0) {
    throw new Error("after save");
  }
}

export function hostedView(): Element {
  return <button onClick={() => advance()}>{() => rounds}</button>;
}

export function hostedCommand(request: string): string | undefined {
  if (request === '{"mode":1}') {
    return JSON.stringify({
      code: 0x41505031,
      identity: { id: "counter", name: "Counter", icon: "" }
    });
  }
  return String(rounds) + "/" + String(state);
}
