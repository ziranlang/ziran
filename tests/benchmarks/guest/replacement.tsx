import type { Element } from "ziran";

// Same installation ID, different graph and function numbering.
let clicks = 0;

// The callback may yield while this body still needs its object and return PC.
export function checkpoint(next: () => number): number {
  const retained = { value: 41 };
  const result = next();
  return retained.value + result;
}

export function hostedView(): Element {
  return <button onClick={() => clicks++}>Replacement</button>;
}

export function hostedCommand(request: string): string {
  if (request === '{"mode":1}') {
    return JSON.stringify({
      code: 0x41505031,
      identity: { id: "counter", name: "Replacement", icon: "" }
    });
  }
  return "replacement/" + String(clicks);
}
