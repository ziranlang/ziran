// Registry end-to-end probe, conflicting content at sequence 2.

// Same sequence as the upgraded revision but different content: installing
// this after sequence 2 must be rejected as a conflict.
export function ProbeService(request: string): string {
  if (request === "api") {
    return JSON.stringify({ id: "probe", api: 1 });
  }
  if (request === "version") {
    return JSON.stringify({ variant: "conflict" });
  }
  return JSON.stringify({ status: "unknown" });
}
