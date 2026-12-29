// A private loopback origin serves real response headers and records requests.
// This worker must keep serving while the coverage runner is in spawnSync.
import { createServer } from "node:http";
import { parentPort } from "node:worker_threads";

// One page of 200 by 100 points, whose left half is red.
function paper() {
  const drawing = "1 0 0 rg 0 0 100 100 re f";
  const objects = [
    "<</Type/Catalog/Pages 2 0 R>>",
    "<</Type/Pages/Kids[3 0 R]/Count 1>>",
    "<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 100]/Contents 4 0 R>>",
    `<</Length ${drawing.length}>>stream\n${drawing}\nendstream`
  ];
  let file = "%PDF-1.4\n";
  let places = "0000000000 65535 f \n";
  objects.forEach((object, i) => {
    places += `${String(file.length).padStart(10, "0")} 00000 n \n`;
    file += `${i + 1} 0 obj${object}endobj\n`;
  });
  return `${file}xref\n0 5\n${places}trailer<</Size 5/Root 1 0 R>>\nstartxref\n${file.length}\n%%EOF`;
}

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
    case "/stalled.wav":
      // The connection stays open, but nothing follows the first bytes.
      res.setHeader("Content-Type", "audio/wav");
      res.setHeader("Content-Length", "100000");
      res.write("RIFF");
      break;
    case "/tone.wav": {
      // Two parts of 100 ms of silence: mono, 8000 Hz, 16 bits.
      const wave = Buffer.alloc(1644);
      wave.write("RIFF");
      wave.writeUInt32LE(1636, 4);
      wave.write("WAVEfmt ", 8);
      wave.writeUInt32LE(16, 16);
      wave.writeUInt16LE(1, 20);
      wave.writeUInt16LE(1, 22);
      wave.writeUInt32LE(8000, 24);
      wave.writeUInt32LE(16000, 28);
      wave.writeUInt16LE(2, 32);
      wave.writeUInt16LE(16, 34);
      wave.write("data", 36);
      wave.writeUInt32LE(1600, 40);
      res.setHeader("Content-Type", "audio/wav");
      res.write(wave.subarray(0, 800));
      setTimeout(() => res.end(wave.subarray(800)), 200);
      break;
    }
    case "/session":
    case "/session-frames":
      // The page goes forward once. Coming back, it says why it was loaded again.
      res.end(
        `${route === "/session" ? "" : `<iframe id=part name=child src=/leaf></iframe><iframe id=other src="http://localhost:${req.headers.host!.split(":")[1]}/leaf"></iframe>`}
<script>onload=()=>{const entry=performance.getEntriesByType('navigation')[0];
if(entry.type==='navigate'){setTimeout(()=>{location.href='/onward';},50);return;}
const why=entry.notRestoredReasons,texts=why.reasons.map(x=>x.reason);
opener.postMessage({type:performance.navigation.type+entry.type,length:history.length,
interfaces:why instanceof NotRestoredReasons && why.reasons.every(x=>x instanceof NotRestoredReasonDetails),
frozen:Object.isFrozen(why.reasons) && Object.isFrozen(why.children),json:JSON.stringify(why.reasons)===JSON.stringify(texts.map(reason=>({reason}))),
texts,src:why.src,id:why.id,name:why.name,url:why.url,
children:why.children.map(x=>({src:x.src,id:x.id,name:x.name,url:x.url,reasons:x.reasons && x.reasons.length,children:x.children && x.children.length}))},'*');};</script>`
      );
      break;
    case "/onward":
      res.end(
        "<script>onload=()=>{setTimeout(()=>{if(performance.getEntriesByType('navigation')[0].notRestoredReasons===null && history.length===2)history.back();},50);};</script>"
      );
      break;
    case "/paper":
      // Browsers draw a PDF file inside a document of its type. Only the canvases of
      // Ziran's viewer let a page look at the result, so they come as an extra.
      res.end(
        `<iframe src=/paper.pdf></iframe><script>onload=()=>{const shown=document.querySelector('iframe').contentDocument;
const canvas=shown.querySelector('canvas');const at=x=>[...canvas.getContext('2d').getImageData(x,60,1,1).data].join();
parent.postMessage({type:shown.contentType,pages:canvas && [canvas.width,canvas.height,at(20),at(240)].join(';')},'*');};</script>`
      );
      break;
    case "/paper.pdf":
      res.setHeader("Content-Type", "application/pdf");
      res.end(paper());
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
