// Registry end-to-end probe, release sequence 2.

// The upgraded revision answers with version 2 so consumers demonstrate that
// both see the new installation after the atomic upgrade.
export function ProbeService(request: string): string {
  if (request === "api") {
    return JSON.stringify({ id: "probe", api: 1 });
  }
  if (request === "version") {
    return JSON.stringify({ version: 2 });
  }
  return JSON.stringify({ status: "unknown" });
}
