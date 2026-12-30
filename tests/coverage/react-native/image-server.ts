import fs from "node:fs";
import http from "node:http";
import { once } from "node:events";
import { randomUUID } from "node:crypto";

// A unique prefix keeps earlier runs out of the picture cache.
export async function imageServer() {
  const prefix = `/${randomUUID()}`;
  const seen = new Map<string, string[][]>();
  const png = fs.readFileSync(
    new URL("../../../modules/react/tests/yellow.png", import.meta.url)
  );
  const server = http.createServer((request, response) => {
    const path = request.url?.slice(prefix.length) ?? "";
    if (!request.url?.startsWith(`${prefix}/`)) {
      response.writeHead(404).end();
      return;
    }
    const key = path.split("/")[1]!;
    const hits = seen.get(key) ?? [];
    hits.push([
      path,
      ...["access-control-allow-credentials", "referrer-policy", "x-picture"].map(
        (header) => String(request.headers[header] ?? "")
      )
    ]);
    seen.set(key, hits);
    if (path.endsWith("-error")) {
      response.writeHead(404).end();
    } else if (path.endsWith("-slow")) {
      response.writeHead(200, {
        "Content-Type": "image/png",
        "Content-Length": png.length
      });
      response.write(png.subarray(0, png.length / 2));
      setTimeout(() => response.end(png.subarray(png.length / 2)), 200);
    } else {
      response
        .writeHead(200, { "Content-Type": "image/png", "Content-Length": png.length })
        .end(png);
    }
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const address = server.address() as import("node:net").AddressInfo;
  return {
    origin: `http://127.0.0.1:${address.port}${prefix}`,
    seen,
    close: () => server.close()
  };
}
