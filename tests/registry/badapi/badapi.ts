// Registry end-to-end fixture whose declared API lies.

// The manifest declares api 2, but the service answers the identity request
// with api 1. The runtime must reject the installation at load time instead
// of serving a wrong contract to consumers.
export function BadapiService(request: string): string {
  if (request === "api") {
    return JSON.stringify({ id: "badapi", api: 1 });
  }
  return JSON.stringify({ status: "unknown" });
}
