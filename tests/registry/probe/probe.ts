// Registry end-to-end probe, release sequence 1.

// The installed service export for the stable ID "probe". Each request is
// answered from this revision only; the deployment script records the
// artifact digest in install.json.
export function ProbeService(request: string): string {
  if (request === "api") {
    return JSON.stringify({ id: "probe", api: 1 });
  }
  if (request === "version") {
    return JSON.stringify({ version: 1 });
  }
  return JSON.stringify({ status: "unknown" });
}
