import { api } from "./api.ts";

// Blob URLs preserve the creating document's origin. The loaded document,
// not the harness, must decode the original octets and select a parser.
function load(
  chapter: string,
  anchors: string,
  source: string,
  type: string,
  expression: string,
  expected: string | number | boolean
) {
  api(chapter).script(
    anchors,
    `const frame=document.createElement('iframe');
const blob=new Blob([${source}],{type:'${type}'});
frame.onload=()=>{const doc=frame.contentDocument;print(${expression});};
frame.src=URL.createObjectURL(blob);document.body.append(frame);`,
    expected
  );
}

load(
  "attributes",
  "meta/charset",
  `'<meta charset=utf-8><p>🌱'`,
  "text/html",
  "doc.body.textContent",
  "🌱"
);
load(
  "semantics",
  "charset",
  `'<meta charset=UTF-8><p>å'`,
  "text/html",
  "doc.characterSet",
  "UTF-8"
);
load(
  "semantics",
  "pragma-directives",
  `'<meta http-equiv="Content-Type" content="text/html;charset=UTF-8"><p>日'`,
  "text/html",
  "doc.body.textContent",
  "日"
);
load(
  "parsing",
  "determining-the-character-encoding",
  `'<meta charset=windows-1252><p>',new Uint8Array([128])`,
  "text/html",
  "doc.body.textContent",
  "€"
);
load(
  "parsing",
  "changing-the-encoding-while-parsing",
  `'<!--'+'x'.repeat(1200)+'--><meta charset=windows-1252><p>',new Uint8Array([233])`,
  "text/html",
  "doc.body.textContent",
  "é"
);
load(
  "urls-and-fetching",
  "extracting-character-encodings-from-meta-elements",
  `'<meta http-equiv=content-type content="text/html; CHARSET = utf-8"><p>漢'`,
  "text/html",
  "doc.characterSet",
  "UTF-8"
);
load(
  "urls-and-fetching",
  "content-type-sniffing",
  `'<b>Text</b>'`,
  "text/plain",
  "doc.contentType + ':' + doc.body.textContent",
  "text/plain:<b>Text</b>"
);
load(
  "document-lifecycle",
  "read-text",
  `'<b>plain</b>'`,
  "text/plain",
  "doc.body.textContent",
  "<b>plain</b>"
);
load(
  "document-lifecycle",
  "read-media",
  `'<svg xmlns="http://www.w3.org/2000/svg" width="8" height="4"/>'`,
  "image/svg+xml",
  "doc.documentElement.localName",
  "svg"
);
load(
  "iana",
  "application/xhtml+xml",
  `'<html xmlns="http://www.w3.org/1999/xhtml"><body><Mixed/></body></html>'`,
  "application/xhtml+xml",
  "doc.body.firstChild.localName",
  "Mixed"
);
load(
  "iana",
  "text/html iana",
  `'<P>one<P>two'`,
  "text/html",
  "doc.body.children.length",
  2
);
const iana = api("iana");
iana.script(
  "text/event-stream",
  `const s=new EventSource('data:text/event-stream,data%3Ayes%0A%0A');s.onmessage=e=>{s.close();print(e.data);};`,
  "yes"
);
iana.check(
  "application/microdata+json",
  "JSON.parse(data.getData('application/microdata+json')).items.length",
  1,
  `const data=new DataTransfer();data.setData('application/microdata+json','{"items":[{"properties":{"name":["Lee"]}}]}');`
);
iana.script(
  "web+-scheme-prefix",
  `try{navigator.registerProtocolHandler('web+123','/open?url=%s');print('accepted');}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}`,
  "SecurityError"
);
const base = "http://127.0.0.1:0";

function page(chapter: string, anchors: string, path: string, expected: string) {
  api(chapter).script(
    anchors,
    `const frame=document.createElement('iframe');frame.src='${base}/${path}';window.onmessage=e=>{if(e.source===frame.contentWindow)print(e.data);};document.body.append(frame);`,
    expected
  );
}

function request(
  chapter: string,
  anchors: string,
  path: string,
  resource: string,
  expression: string,
  expected: string | boolean
) {
  api(chapter).script(
    anchors,
    `const frame=document.createElement('iframe');frame.src='${base}/${path}';document.body.append(frame);
setTimeout(()=>fetch('${base}/inspect/${resource}').then(r=>r.json()).then(hit=>print(${expression})),1000);`,
    expected
  );
}

page("document-lifecycle", "read-multipart-x-mixed-replace", "multipart", "part");
page("iana", "multipart/x-mixed-replace", "multipart", "part");
page("speculative-loading", "the-refresh-header", "refresh", "/arrived");
request(
  "links",
  "hyperlink-auditing the-ping-headers",
  "ping",
  "audit",
  "hit.method==='POST' && hit.pingTo.endsWith('/destination')",
  true
);
request("iana", "text/ping", "ping", "audit", "hit.type", "text/ping");
request("semantics", "early-hints", "early", "early.css", "hit.method", "GET");
request(
  "semantics",
  "processing-link-headers",
  "link",
  "resource.css",
  "hit.method",
  "GET"
);
request(
  "speculative-loading",
  "the-speculation-rules-header",
  "rules",
  "rules.json",
  "hit.method",
  "GET"
);
request(
  "speculative-loading",
  "the-sec-speculation-tags-header",
  "rules",
  "target",
  "hit.tags.includes('article')",
  true
);
request(
  "iana",
  "application/speculationrules+json",
  "rules",
  "target",
  "hit.purpose.includes('prefetch')",
  true
);
const contexts = api("browsers");
contexts.script(
  "browsing-context-group-switches-due-to-cross-origin-opener-policy cross-origin-opener-policies the-coop-headers",
  `const popup=window.open('${base}/isolated');setTimeout(()=>print(popup!==null && popup.closed),500);`,
  true
);
contexts.script(
  "coop-reporting",
  `window.onmessage=e=>print(e.data);window.open('${base}/report');`,
  true
);
page(
  "browsers",
  "coep the-coep-headers embedder-policy-checks",
  "embed-policy",
  "blocked"
);
const spec = api("speculative-loading");
spec.script(
  "the-x-frame-options-header",
  `let embedded=false;window.onmessage=()=>embedded=true;const f=document.createElement('iframe');f.src='${base}/deny';f.onload=()=>setTimeout(()=>print(embedded),100);document.body.append(f);`,
  false
);
spec.check(
  "speculative-loading speculation-rules",
  "HTMLScriptElement.supports('speculationrules')",
  true
);
spec.check("nav-traversal-ui", "navigation.canGoBack", false);

function prefetch(
  chapter: string,
  anchors: string,
  target: string,
  rule: object,
  expression: string,
  expected: string | boolean
) {
  const rules = JSON.stringify({
    prefetch: [{ source: "list", urls: [`${base}/${target}`], ...rule }]
  });
  api(chapter).script(
    anchors,
    `const s=document.createElement('script');s.type='speculationrules';s.textContent=${JSON.stringify(rules)};document.head.append(s);
setTimeout(()=>fetch('${base}/inspect/${target}').then(r=>r.json()).then(hit=>print(${expression})),1000);`,
    expected
  );
}
// Speculative requests are discretionary. A missing fetch fails a positive
// scheduling benchmark, even if the user agent is allowed to skip one.
prefetch(
  "speculative-loading",
  "speculation-rules-data-model speculation-rules-processing-model navigational-prefetching speculative-loading-heuristics",
  "eager",
  { eagerness: "immediate" },
  "hit.purpose.includes('prefetch')",
  true
);
prefetch(
  "speculative-loading",
  "speculation-rules-parsing speculative-loading-injected-content speculative-loading-security",
  "bad-rule",
  { eagerness: "invalid" },
  "hit.method===undefined",
  true
);
prefetch(
  "webappapis",
  "speculation-rules-parse-results",
  "invalid-key",
  { unsupported: true },
  "hit.method===undefined",
  true
);
prefetch(
  "speculative-loading",
  "speculative-loading-privacy speculative-loading-cross-site-requests speculative-loading-identity-joining speculative-loading-state-partitioning",
  "private",
  { referrer_policy: "no-referrer" },
  "hit.method==='GET' && !hit.referrer && !hit.cookie",
  true
);
prefetch(
  "speculative-loading",
  "speculative-loading-ip-anonymization",
  "anonymous",
  { requires: ["anonymous-client-ip-when-cross-origin"] },
  "hit.method===undefined",
  true
);
api("parsing").script(
  "speculative-html-parsing",
  `const frame=document.createElement('iframe');frame.srcdoc='<script src="data:text/javascript,void%200"></script><img src="${base}/scan">';document.body.append(frame);setTimeout(()=>fetch('${base}/inspect/scan').then(r=>r.json()).then(hit=>print(hit.method)),500);`,
  "GET"
);
