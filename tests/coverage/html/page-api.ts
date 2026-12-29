import { programs } from "./api.ts";

function page(members: string[], body: string) {
  programs.push({
    features: members.map((m) =>
      m.startsWith("sections/")
        ? m
        : `DOM ${/^[a-z-]+\//.test(m) ? m : (m.includes("(") ? "method/" : "attribute/") + m}`
    ),
    body,
    expected: "true"
  });
}

const obsolete = "sections/obsolete.html#";
page(
  [
    "interface/DOMParser",
    "DOMParser.parseFromString(string, type)",
    "enum/DOMParserSupportedType",
    "enum-value/DOMParserSupportedType.text/html",
    "Document.head",
    "Document.body",
    "Document.title",
    "HTMLTitleElement.text"
  ],
  `const doc=new DOMParser().parseFromString("<title> A   B </title><p>x","text/html");
 const title=doc.head.firstChild;const parsed=doc.title==="A B" && doc.body.firstChild.localName==="p";
 title.text="new";print(parsed && doc.title==="new" && title.text==="new");`
);
page(
  ["interface/XMLSerializer", "XMLSerializer.serializeToString(root)"],
  `const doc=new DOMParser().parseFromString("<r><a>&amp;</a></r>","application/xml");print(new XMLSerializer().serializeToString(doc)==="<r><a>&amp;</a></r>");`
);
page(
  ["Range.createContextualFragment(string)"],
  `const table=document.createElement("table");const r=document.createRange();r.selectNodeContents(table);const f=r.createContextualFragment("<tr><td>A");print(f.firstChild.localName==="tbody" && f.firstChild.firstChild.firstChild.textContent==="A");`
);
page(
  [
    "Element.innerHTML",
    "Element.outerHTML",
    "Element.insertAdjacentHTML(position, string)",
    "HTMLTemplateElement.content"
  ],
  `const host=document.createElement("div");host.innerHTML="<template><b>A</b></template>";const t=host.firstChild;t.insertAdjacentHTML("afterend","<em>B");print(t.content.firstChild.textContent==="A" && t.firstChild===null && host.lastChild.outerHTML==="<em>B</em>");`
);
for (const [key, attr] of [
  ["alinkColor", "alink"],
  ["bgColor", "bgcolor"],
  ["fgColor", "text"],
  ["linkColor", "link"],
  ["vlinkColor", "vlink"]
]) {
  page(
    [
      `Document.${key}`,
      ...(key === "bgColor" ? [obsolete + "other-elements,-attributes-and-apis"] : [])
    ],
    `window.document.${key}="red";const written=document.body.getAttribute("${attr}")==="red";document.body.setAttribute("${attr}","blue");print(written && window.document.${key}==="blue");`
  );
}
for (const [name, markup] of [
  ["anchors", "<a name=x></a>"],
  ["images", "<img>"],
  ["links", "<a href=#x></a>"],
  ["scripts", "<script type=text/plain></script>"],
  ["embeds", "<embed>"],
  ["plugins", "<embed>"],
  ["forms", "<form></form>"]
]) {
  page(
    [
      `Document.${name}`,
      ...(name === "anchors" ? [obsolete + "obsolete-but-conforming-features"] : [])
    ],
    `const list=window.document.${name};const n=list.length;document.body.innerHTML="${markup}";const node=document.body.firstChild;const added=list.length===n+1 && list[n]===node;node.remove();print(added && list.length===n);`
  );
}
page(
  ["Document.getElementsByName(elementName)"],
  `const list=document.getElementsByName("field");document.body.innerHTML="<input name=field><input id=field>";print(list.length===1 && list[0]===document.body.firstChild);`
);
page(
  ["Document.dir"],
  `window.document.dir="rtl";const changed=document.documentElement.dir==="rtl";document.documentElement.dir="ltr";print(changed && window.document.dir==="ltr");`
);
page(
  [
    "interface/Window",
    "interface/WindowProxy",
    "Window.self",
    "Window.window",
    "Window.document",
    "Document.defaultView",
    "Document.location",
    "Window.location"
  ],
  `const w=document.defaultView;print(w===window && w.window===w && w.self===w && w.document===document && document.location===w.location);`
);
page(
  [
    "HTMLIFrameElement.contentDocument",
    "HTMLIFrameElement.contentWindow",
    "Window.parent",
    "Window.frames",
    "Window.frameElement",
    "Window.length",
    "Window.top"
  ],
  `const frame=document.createElement("iframe");const n=window.length;document.body.append(frame);const child=frame.contentWindow;print(window.length===n+1 && window.frames[n]===child && child.frameElement===frame && child.parent===window && child.top===window.top && child.document===frame.contentDocument);`
);
page(
  ["Window.name", "Window.status"],
  `window.name="context";window.status="done";print(window.name==="context" && window.status==="done");`
);
page(
  [
    "interface/WindowOrWorkerGlobalScope",
    "WindowOrWorkerGlobalScope.atob(data)",
    "WindowOrWorkerGlobalScope.btoa(data)"
  ],
  `const encoded=window.btoa("Hi!");print(encoded==="SGkh" && window.atob(encoded)==="Hi!");`
);
page(
  [
    "interface/HTMLHyperlinkElementUtils",
    "HTMLHyperlinkElementUtils.href",
    "HTMLHyperlinkElementUtils.target",
    "HTMLAnchorElement.text"
  ],
  `const a=document.createElement("a");a.href="https://waozi.xyz/a/../b";a.target="tab";a.text="Click";print(a.href==="https://waozi.xyz/b" && a.getAttribute("target")==="tab" && a.textContent==="Click");`
);
for (const [key, value] of Object.entries({
  protocol: "https:",
  origin: "https://waozi.xyz:8443",
  username: "user",
  password: "pass",
  host: "waozi.xyz:8443",
  hostname: "waozi.xyz",
  port: "8443",
  pathname: "/b",
  search: "?q=3",
  hash: "#c"
})) {
  page(
    [
      `HyperlinkElementUtils.${key}`,
      ...(key === "origin" ? ["interface/HyperlinkElementUtils"] : [])
    ],
    `const a=document.createElement("a");a.href="https://user:pass@waozi.xyz:8443/a/../b?q=3#c";const first=a.${key}==="${value}";a.href="http://ziran-lang.org/";print(first && a.${key}!=="${value}");`
  );
}
for (const key of ["type", "hreflang"]) {
  page(
    [`HyperlinkElementUtils.${key}`],
    `const a=document.createElement("a");a.${key}="first";const written=a.getAttribute("${key}")==="first";a.setAttribute("${key}","second");print(written && a.${key}==="second");`
  );
}
