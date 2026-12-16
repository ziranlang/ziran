import { createServer } from "node:http";
import { workerData } from "node:worker_threads";

// The compiler and drivers run synchronously. Keep their loopback endpoint
// responsive in a worker, using a private ephemeral port for each suite.
const state = new Int32Array(workerData);

function ready(port) {
  Atomics.store(state, 0, port);
  Atomics.notify(state, 0);
}

const server = createServer((req, res) => {
  const url = new URL(req.url, "http://127.0.0.1");
  const status = /^\/status\/([2-5]\d\d)$/.exec(url.pathname);
  const chunks = [];
  req.on("data", (chunk) => chunks.push(chunk));
  req.on("end", () => {
    if (url.pathname === "/json-shape") {
      res.writeHead(200, { "Content-Type": "application/json" });
      res.end(
        JSON.stringify({
          $type: "data",
          kind: "sample",
          items: [{ $type: "inner", kind: 7, items: { value: 9 } }],
          nested: { answer: 42 }
        })
      );
      return;
    }
    if (url.pathname === "/binary") {
      res.writeHead(200, { "Content-Type": "application/octet-stream" });
      res.end(Buffer.concat(chunks));
      return;
    }
    if (url.pathname === "/multipart") {
      const boundary = /boundary=([^;]+)/.exec(req.headers["content-type"] ?? "")?.[1];
      const parts = [];
      if (boundary) {
        for (const section of Buffer.concat(chunks)
          .toString("latin1")
          .split(`--${boundary}`)
          .slice(1, -1)) {
          const at = section.indexOf("\r\n\r\n");
          const headers = Buffer.from(section.slice(2, at), "latin1")
            .toString("utf8")
            .split("\r\n");
          parts.push([
            headers,
            Buffer.from(section.slice(at + 4, -2), "latin1").toString("hex")
          ]);
        }
      }
      res.writeHead(200, { "Content-Type": "application/json" });
      res.end(JSON.stringify({ parts }));
      return;
    }
    if (url.pathname === "/redirect" || url.pathname === "/permanent") {
      res.writeHead(url.pathname === "/redirect" ? 302 : 301, {
        Location: "/echo?redirected=yes"
      });
      res.end();
      return;
    }
    if (url.pathname === "/lines") {
      res.writeHead(200, {
        "Content-Type": "text/plain; charset=utf-8",
        Link: '</items?page=2>; rel="next", </items?page=7>; rel="last"'
      });
      res.end("alpha\nbeta\n");
      return;
    }
    const json = JSON.stringify({
      method: req.method,
      path: url.pathname,
      query: url.search.slice(1),
      body: Buffer.concat(chunks).toString("utf8"),
      content_type: req.headers["content-type"] ?? ""
    });
    res.writeHead(status ? Number(status[1]) : url.pathname === "/echo" ? 200 : 404, {
      "Content-Type": "application/json",
      "Content-Length": Buffer.byteLength(json)
    });
    res.end(json);
  });
});
server.once("error", () => ready(-1));
server.listen(0, "127.0.0.1", () => ready(server.address().port));
