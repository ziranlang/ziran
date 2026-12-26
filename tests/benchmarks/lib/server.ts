import http from "node:http";
import type { AddressInfo } from "node:net";

// Serves the staged artifacts of both runtimes from one loopback port. Every
// response is uncached and uncompressed, so each visit downloads everything.
export async function serve(assets: Map<string, Buffer>) {
  const server = http.createServer((req, res) => {
    const url = new URL(req.url!, "http://localhost").pathname;
    const asset = assets.get(url);
    if (!asset) {
      res.writeHead(404).end();
      return;
    }
    res.writeHead(200, {
      "Content-Type": url.endsWith(".html")
        ? "text/html"
        : url.endsWith(".js") || url.endsWith(".mjs")
          ? "text/javascript"
          : url.endsWith(".css")
            ? "text/css"
            : url.endsWith(".wasm")
              ? "application/wasm"
              : "application/octet-stream",
      "Cache-Control": "no-store"
    });
    res.end(asset);
  });
  await new Promise<void>((resolve, reject) =>
    server.once("error", reject).listen(0, "127.0.0.1", resolve)
  );
  const address = server.address();
  if (!address || typeof address === "string") {
    throw Error("Expected an HTTP port");
  }
  return { port: address.port, close: () => server.close() };
}
