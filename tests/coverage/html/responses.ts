// A private loopback origin serves real response headers and records requests.
// This worker must keep serving while the coverage runner is in spawnSync.
import { createServer } from "node:http";
import { parentPort } from "node:worker_threads";

const hits = new Map<string, Record<string, string | undefined>>();
const server = createServer((req, res) => {
  const route = req.url!;
  const reply = (code: string) => `<script>parent.postMessage(${code},'*')</script>`;
  res.setHeader("Access-Control-Allow-Origin", "*");
  res.setHeader("Content-Type", "text/html");
  if (route.startsWith("/inspect/")) {
    res.setHeader("Content-Type", "application/json");
    res.end(JSON.stringify(hits.get(route.slice(8)) ?? {}));
    hits.delete(route.slice(8));
    return;
  }
  hits.set(route, {
    method: req.method,
    type: req.headers["content-type"],
    pingTo: req.headers["ping-to"] as string,
    purpose: req.headers["sec-purpose"] as string,
    tags: req.headers["sec-speculation-tags"] as string,
    cookie: req.headers.cookie,
    referrer: req.headers.referer
  });
  switch (route) {
    case "/isolated":
      res.setHeader("Cross-Origin-Opener-Policy", "same-origin");
      res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
      res.end(reply("crossOriginIsolated"));
      break;
    case "/embed-policy":
      res.setHeader("Cross-Origin-Embedder-Policy", "require-corp");
      res.end(
        `<script>const img=new Image(); img.onload=()=>parent.postMessage('loaded','*'); img.onerror=()=>parent.postMessage('blocked','*'); img.src='http://localhost:${req.headers.host!.split(":")[1]}/pixel.svg';</script>`
      );
      break;
    case "/pixel.svg":
      res.setHeader("Content-Type", "image/svg+xml");
      res.end('<svg xmlns="http://www.w3.org/2000/svg" width="2" height="2"/>');
      break;
    case "/bars":
      res.end('<script>opener.postMessage(window.toolbar.visible,"*")</script>');
      break;
    case "/report":
      res.setHeader(
        "Cross-Origin-Opener-Policy-Report-Only",
        'same-origin; report-to="coverage"'
      );
      res.setHeader(
        "Reporting-Endpoints",
        `coverage="http://${req.headers.host}/reporting"`
      );
      res.end('<script>opener.postMessage(opener!==null,"*")</script>');
      break;
    case "/deny":
      res.setHeader("X-Frame-Options", "DENY");
      res.end(reply('"embedded"'));
      break;
    case "/refresh":
      res.setHeader("Refresh", "0; url=/arrived");
      res.end();
      break;
    case "/arrived":
      res.end(reply("location.pathname"));
      break;
    case "/early":
      res.writeEarlyHints({ link: "</early.css>; rel=preload; as=style" });
      res.end(reply('"early"'));
      break;
    case "/link":
      res.setHeader("Link", "</resource.css>; rel=preload; as=style");
      res.end(reply('"linked"'));
      break;
    case "/early.css":
    case "/resource.css":
      res.setHeader("Content-Type", "text/css");
      res.end("body{color:green}");
      break;
    case "/ping":
      res.end(
        `<a target=target ping=/audit href=/destination>Go</a><iframe name=target></iframe><script>document.querySelector('a').click()</script>`
      );
      break;
    case "/rules":
      res.setHeader("Speculation-Rules", '"/rules.json"');
      res.end(reply('"loaded"'));
      break;
    case "/rules.json":
      res.setHeader("Content-Type", "application/speculationrules+json");
      res.end(
        JSON.stringify({
          prefetch: [{ source: "list", urls: ["/target"], tag: "article" }]
        })
      );
      break;
    case "/multipart":
      res.setHeader("Content-Type", "multipart/x-mixed-replace; boundary=edge");
      res.end(
        "--edge\r\nContent-Type: text/html\r\n\r\n" +
          reply('"part"') +
          "\r\n--edge--\r\n"
      );
      break;
    default:
      res.end("<p>target");
  }
});
server.listen(0, "127.0.0.1", () => {
  const address = server.address();
  if (!address || typeof address === "string") {
    throw Error("No HTTP test port");
  }
  parentPort!.postMessage(`http://127.0.0.1:${address.port}`);
});
