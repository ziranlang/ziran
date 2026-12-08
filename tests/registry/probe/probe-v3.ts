// Registry end-to-end probe, release sequence 3.

// The second upgrade revision answers with version 3 so the concurrent
// install race can assert that the current pointer never ends below the
// highest sequence that completed.
export function ProbeService(request: string): string {
  if (request === "api") {
    return JSON.stringify({ id: "probe", api: 1 });
  }
  if (request === "version") {
    return JSON.stringify({ version: 3 });
  }
  return JSON.stringify({ status: "unknown" });
}
