import { api } from "./api.ts";

const dom = api("dom");
dom.check(
  "dom-tree-accessors",
  "document.body.parentNode===document.documentElement",
  true
);
dom.check(
  "reporting-document-loading-status",
  "['loading','interactive','complete'].includes(document.readyState)",
  true
);
dom.check(
  "resource-metadata-management",
  "document.title",
  "A B",
  "document.title='  A  B  ';"
);
dom.check(
  "html-element-constructors elements-in-the-dom",
  "new Option('label','val').value",
  "val"
);
dom.check("ancestor-origins", "location.ancestorOrigins.length", 0);
dom.element(
  "the-documentorshadowroot-interface",
  "<input>",
  "document.activeElement===el",
  true,
  "el.focus();"
);
dom.element(
  "the-innertext-idl-attribute",
  "<div>A<br>B<span hidden>C</span></div>",
  "el.innerText",
  "A\nB"
);
dom.element(
  "the-style-attribute",
  '<span style="color:red">',
  "getComputedStyle(el).color",
  "rgb(255, 0, 0)"
);
dom.element(
  "embedding-custom-non-visible-data-with-the-data-*-attributes",
  "<b data-unit-cost=12>",
  "el.dataset.unitCost",
  12
);
dom.element(
  "requirements-relating-to-the-bidirectional-algorithm user-agent-conformance-criteria",
  "<div dir=auto>123 עברית</div>",
  "getComputedStyle(el).direction",
  "rtl"
);
dom.element("wai-aria", "<button aria-label=Save>", "el.ariaLabel", "Save");
dom.element(
  "render-blocking-mechanism",
  "<style blocking=render></style>",
  "el.blocking.contains('render')",
  true
);
const insertion = api("dynamic-markup-insertion");
const doc = "const doc=document.implementation.createHTMLDocument('old'); doc.open();";
insertion.check(
  "opening-the-input-stream dynamic-markup-insertion",
  "doc.childNodes.length",
  0,
  doc
);
insertion.check(
  "document.write() closing-the-input-stream",
  "doc.body.innerHTML",
  "<b>A</b>",
  doc + "doc.write('<b>A');doc.close();"
);
insertion.check(
  "document.writeln()",
  "doc.body.textContent",
  "A\nB",
  doc + "doc.writeln('A');doc.write('B');doc.close();"
);
insertion.check(
  "the-domparser-interface dom-parsing-and-serialization",
  "new DOMParser().parseFromString('<p>one<p>two','text/html').body.children.length",
  2
);
insertion.check(
  "the-xmlserializer-interface",
  "new XMLSerializer().serializeToString(new DOMParser().parseFromString('<x a=\"1\"/>','application/xml'))",
  '<x a="1"/>'
);
insertion.element(
  "the-innerhtml-property html-serialization-methods",
  "<div></div>",
  "el.innerHTML",
  "&lt;b&gt;",
  "el.textContent='<b>';"
);
insertion.element(
  "the-outerhtml-property",
  "<span>old</span>",
  "host.firstChild.localName",
  "strong",
  "el.outerHTML='<strong>new</strong>';"
);
insertion.element(
  "the-insertadjacenthtml()-method",
  "<p>after</p>",
  "el.textContent",
  "beforeafter",
  "el.insertAdjacentHTML('afterbegin','<b>before</b>');"
);
insertion.element(
  "the-createcontextualfragment()-method",
  "<table></table>",
  "range.createContextualFragment('<tr><td>A').firstChild.localName",
  "tbody",
  "const range=document.createRange();range.selectNodeContents(el);"
);
insertion.check(
  "html-parsing-methods",
  "Document.parseHTMLUnsafe('<p>x').body.firstChild.textContent",
  "x"
);
insertion.script(
  "html-streaming-methods",
  "const el=document.createElement('div');const writer=el.streamHTMLUnsafe().getWriter();writer.write('<b>A');writer.write('B</b>');writer.close().then(()=>print(el.innerHTML));",
  "<b>AB</b>"
);
insertion.check(
  "the-sanitizer-interface sanitizer-configuration",
  "sanitizer.get().elements.some(e=>e.name==='b')",
  true,
  "const sanitizer=new Sanitizer({elements:['b']});"
);
insertion.script(
  "configuration-invariants",
  "try{new Sanitizer({elements:['b'],removeElements:['b']});print('accepted');}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}",
  "TypeError"
);
for (const [anchors, markup, selector] of [
  [
    "html-sanitization introduction-12 safe-and-unsafe",
    "<p>x</p><script>1</script>",
    "script"
  ],
  [
    "sanitization-algorithms sanitization-constants sanitizer-security-considerations",
    '<img onload="1">',
    "[onload]"
  ],
  [
    "sanitizer-security-mxss",
    '<svg><foreignObject><p onclick="1">x</p></foreignObject></svg>',
    "[onclick]"
  ],
  [
    "sanitizer-security-script-gadgets",
    '<a href="javascript:void(0)">link</a>',
    "[href]"
  ],
  [
    "sanitizer-security-server-reflected",
    '<b onmouseover="1">text</b>',
    "[onmouseover]"
  ]
]) {
  insertion.element(
    anchors,
    "<section></section>",
    `el.querySelector('${selector}')===null`,
    true,
    `el.setHTML(${JSON.stringify(markup)});`
  );
}
insertion.element(
  "sanitizer-security-dom-clobbering",
  "<div></div>",
  "el.querySelector('[id]')===null",
  true,
  `el.setHTML('<span id="name"></span>',{sanitizer:{removeAttributes:['id','name']}});`
);
const xml = api("xhtml");
xml.check(
  "the-xhtml-syntax parsing-xhtml-documents",
  `new DOMParser().parseFromString('<html xmlns="http://www.w3.org/1999/xhtml"><Body/></html>','application/xhtml+xml').documentElement.firstChild.localName`,
  "Body"
);
xml.check(
  "writing-xhtml-documents",
  `new DOMParser().parseFromString('<a><b></a>','application/xml').getElementsByTagName('parsererror').length>0`,
  true
);
xml.check(
  "parsing-xhtml-fragments serialising-xhtml-fragments",
  "root.innerHTML",
  "<Child/>",
  `const root=new DOMParser().parseFromString('<root/>','application/xml').documentElement;root.innerHTML='<Child/>';`
);
const other = api("semantics-other");
other.element(
  "case-sensitivity-of-selectors selectors",
  "<input type=TeXT>",
  "el.matches('INPUT[type=text]')",
  true
);
other.element(
  "case-sensitivity-of-the-css-'attr()'-function",
  "<div data-A=hi></div><style>div::before{content:attr(DATA-A)}</style>",
  "getComputedStyle(el,'::before').content",
  '"hi"'
);
other.element(
  "pseudo-classes disabled-elements",
  "<fieldset disabled><button></button></fieldset>",
  "el.firstChild.matches(':disabled')",
  true
);
other.element(
  "rel-up",
  '<a rel="up up" href=\"#chapter\">Up</a>',
  "el.relList.length",
  1
);
api("tables").element(
  "forming-a-table table-processing-model table-layout-techniques",
  `<table><tr><td colspan=2>A<tr><td style="width:30px">1<td style="width:30px">2</table>`,
  "el.rows[0].cells[0].offsetWidth>=60",
  true
);
const links = api("links");
// DOMTokenList preserves spelling and removes duplicate relation tokens.
// These assertions cover relation tokenization, not network side effects.
for (const rel of "author bookmark canonical dns-prefetch expect external help license manifest modulepreload next nofollow noopener noreferrer opener pingback preconnect prefetch preload prev privacy-policy search stylesheet tag terms-of-service alternate icon".split(
  " "
)) {
  const tag = [
    "bookmark",
    "external",
    "nofollow",
    "noopener",
    "noreferrer",
    "opener",
    "tag"
  ].includes(rel)
    ? "a"
    : "link";
  links.element(
    ["alternate", "icon"].includes(rel) ? `rel-${rel}` : `link-type-${rel}`,
    `<${tag} rel="${rel}  ${rel}\tother">`,
    `el.relList.length===2 && el.relList.item(0)==='${rel}'`,
    true
  );
}
links.element(
  "sequential-link-types linkTypes",
  "<link rel='next prev'>",
  "el.relList.contains('prev') && el.relList.contains('next')",
  true
);
links.element(
  "other-link-types",
  "<a rel='x-extension x-extension'>",
  "el.relList.item(0)",
  "x-extension"
);
links.element(
  "links links-created-by-a-and-area-elements introduction-2",
  "<a href='#target'>Jump</a>",
  "el.hash",
  "#target"
);
links.element(
  "api-for-a-and-area-elements api-for-hyperlink-elements",
  "<area href='https://example.org:443/q?x=1'>",
  "el.origin",
  "https://example.org"
);
links.element(
  "downloading-resources",
  "<a download='A &amp; B.txt'>",
  "el.download",
  "A & B.txt"
);
const url = api("urls-and-fetching");
url.check(
  "resolving-urls urls terminology-2",
  "new URL('../x y','https://example.org/a/b').href",
  "https://example.org/x%20y"
);
url.check(
  "document-base-urls",
  "doc.querySelector('a').href",
  "https://example.org/sub/a",
  `const doc=new DOMParser().parseFromString('<base href="https://example.org/sub/"><a href=a>A</a>','text/html');`
);
url.element(
  "blocking-attributes",
  "<link blocking='render'>",
  "el.blocking.supports('render')",
  true
);
url.script(
  "fetching-resources terminology-3",
  "fetch('data:text/plain,Hello%20World').then(r=>r.text()).then(t=>print(t));",
  "Hello World"
);
const semantics = api("semantics");
semantics.element(
  "processing-the-media-attribute",
  "<style media='not all'>#item{display:none}</style><span id=item>Hi</span>",
  "getComputedStyle(host.lastChild).display",
  "inline"
);
semantics.element(
  "processing-the-type-attribute",
  "<style type='text/plain'>p{display:none}</style>",
  "el.sheet===null",
  true
);
semantics.element(
  "interactions-of-styling-and-scripting",
  "<style>p{display:none}</style><p>text</p>",
  "getComputedStyle(host.lastChild).display",
  "block",
  "el.disabled=true;"
);
semantics.script(
  "fetching-and-processing-a-resource-from-a-link-element",
  "const link=document.createElement('link');link.rel='stylesheet';link.href='data:text/css,body%7Bcolor%3Ared%7D';link.onload=()=>print(link.sheet!==null);document.head.append(link);",
  true
);
const scripting = api("scripting");
scripting.check(
  "scriptingLanguages scripting-3",
  "HTMLScriptElement.supports('module') && !HTMLScriptElement.supports('text/plain')",
  true
);
scripting.check(
  "script-processing-model",
  "document.body.dataset.value",
  "ran",
  `const script=document.createElement('script');script.textContent='document.body.dataset.value="ran"';document.head.append(script);`
);
scripting.element(
  "template-XSLT-XPath",
  "<template><i>inside</i></template>",
  "document.evaluate('count(.//i)',el,null,XPathResult.NUMBER_TYPE,null).numberValue",
  0
);
scripting.element(
  "scriptTagXSLT",
  "<script type=text/plain>abc</script>",
  "document.evaluate('string(.)',el,null,XPathResult.STRING_TYPE,null).stringValue",
  "abc"
);
const parser = api("parsing");
parser.check(
  "scripts-that-modify-the-page-as-it-is-being-parsed",
  "frame.contentDocument.body.innerText",
  "middle",
  `const frame=document.createElement('iframe');document.body.append(frame);const doc=frame.contentDocument;doc.open();doc.write('<body><script>document.write("middle")</script>');doc.close();`
);
parser.check(
  "coercing-an-html-dom-into-an-infoset",
  "new XMLSerializer().serializeToString(document.createElement('br')).includes('xmlns=')",
  true
);
const attr = api("attributes");
attr.element(
  "HTML_elements/itemscope",
  "<div itemscope=false><b></b></div>",
  "el.firstChild.closest('[itemscope]')===el",
  true
);
attr.element(
  "HTML_elements/itemprop",
  '<span itemprop="name title">Title</span>',
  "el.matches('[itemprop~=title]')",
  true
);
attr.element(
  "HTML_elements/itemtype",
  "<div itemscope itemtype='https://schema.org/Event https://schema.org/Thing'></div>",
  `el.matches('[itemtype~="https://schema.org/Event"]')`,
  true
);
attr.element(
  "HTML_elements/itemid",
  "<div itemscope itemtype='https://schema.org/Thing' itemid='https://EXAMPLE.org:443/p'></div>",
  "new URL(el.getAttribute('itemid')).href",
  "https://example.org/p"
);
attr.element(
  "HTML_elements/itemref",
  "<div itemscope itemref=x></div><data id=x itemprop=n value=42></data>",
  "document.getElementById(el.getAttribute('itemref')).value",
  42
);
attr.element(
  "link/color",
  "<link rel=mask-icon color='#123456'>",
  "CSS.supports('color',el.getAttribute('color'))",
  true
);
const micro = api("microdata");
// Test individual value and name conversions required by the specified output
// formats. No claim about complete vCard, iCalendar or JSON document export.
micro.element(
  "the-microdata-model values",
  "<div itemscope><data itemprop=price value=42>forty two</data></div>",
  "el.querySelector('[itemprop=price]').value",
  42
);
micro.element(
  "conversion-to-vcard converting-html-to-other-formats",
  "<div itemscope itemtype='http://microformats.org/profile/hcard'><a itemprop=url href='https://EXAMPLE.org:443/person'>Contact</a></div>",
  "el.querySelector('[itemprop=url]').href",
  "https://example.org/person"
);
micro.element(
  "conversion-to-icalendar",
  "<div itemscope itemtype='http://microformats.org/profile/hcalendar#vevent'><time itemprop=dtstart datetime='2026-01-02T12:00:00+02:00'>Noon</time></div>",
  "new Date(el.querySelector('[itemprop=dtstart]').dateTime).toISOString()",
  "2026-01-02T10:00:00.000Z"
);
micro.element(
  "json encoding-microdata",
  `<div itemscope><meta itemprop=name content='A &amp; B'><meta itemprop=name content='C'></div>`,
  `JSON.stringify(Array.from(el.querySelectorAll('[itemprop=name]'),node=>node.content))`,
  '["A & B","C"]'
);
micro.element(
  "microdata-and-other-namespaces",
  `<div itemscope><svg><title itemprop=name>X</title></svg><span itemprop=name>Y</span></div>`,
  "Array.from(el.querySelectorAll('[itemprop=name]')).filter(x=>x instanceof HTMLElement).length",
  1
);
micro.element(
  "examples-4",
  "<article itemscope><a itemprop=license href='https://example.org/license'>License</a></article>",
  "el.firstChild.pathname",
  "/license"
);
const microsyntax = api("common-microsyntaxes");
microsyntax.element(
  "global-dates-and-times time-zones",
  "<time datetime='2024-03-01T00:15:00+01:00'>",
  "new Date(el.dateTime).toISOString()",
  "2024-02-29T23:15:00.000Z"
);
microsyntax.element(
  "durations",
  "<time datetime='PT1H30M'>",
  "Temporal.Duration.from(el.dateTime).total('minutes')",
  90
);
microsyntax.element(
  "yearless-dates",
  "<time datetime='--02-29'>",
  "Temporal.PlainMonthDay.from(el.dateTime).day",
  29
);
microsyntax.element(
  "vaguer-moments-in-time",
  "<time datetime='2024-02'>",
  "Temporal.PlainYearMonth.from(el.dateTime).daysInMonth",
  29
);
microsyntax.script(
  "lists-of-dimensions",
  `const f=document.createElement('iframe');f.width=200;f.onload=()=>print(f.contentWindow?.frames[0].innerWidth);f.srcdoc='<frameset cols="25%,*" border=0><frame><frame></frameset>';document.body.append(f);`,
  50
);
microsyntax.element(
  "lists-of-floating-point-numbers",
  "<map name=m><area coords='1, 2,3.5,4'></map>",
  "el.areas[0].coords.split(',').map(Number).join('/')",
  "1/2/3.5/4"
);
const infra = api("infrastructure");
infra.check(
  "xml interactions-with-xpath-and-xslt",
  "doc.evaluate('count(/r/i)',doc,null,XPathResult.NUMBER_TYPE,null).numberValue",
  2,
  "const doc=new DOMParser().parseFromString('<r><i/><i/></r>','application/xml');"
);
infra.check(
  "conformance-classes dependencies",
  "document.createElement('P').namespaceURI",
  "http://www.w3.org/1999/xhtml"
);
infra.check(
  "policy-controlled-features",
  "document.featurePolicy.allowsFeature('unknown-feature')",
  false
);
infra.script(
  "parallelism resources",
  "Promise.all([fetch('data:,A'),fetch('data:,B')]).then(responses=>print(responses.length));",
  2
);
infra.element(
  "scripting-2",
  "<noscript><b>A</b></noscript>",
  "el.childElementCount",
  0
);
api("introduction").script(
  "serialisability-of-script-execution common-pitfalls-to-avoid-when-using-the-scripting-apis",
  "let count=0;setTimeout(()=>print(count),0);count++;count++;",
  2
);
api("sections").element(
  "exposing-outlines-to-users",
  "<article><h1>Book</h1><section><h2>Part</h2></section></article>",
  "Array.from(el.querySelectorAll('h1,h2'),h=>h.textContent).join('/')",
  "Book/Part"
);
api("interaction").element(
  "introduction-10",
  "<p>unique-123</p>",
  "window.find('unique-123')",
  true
);
api("interaction").check(
  "user-activation-user-agent-automation",
  "navigator.userActivation.isActive",
  false,
  "document.dispatchEvent(new MouseEvent('click',{bubbles:true}));"
);
api("webstorage").check(
  "cross-directory-attacks",
  "child.localStorage.getItem('directory-key')",
  "one",
  "const frame=document.createElement('iframe');document.body.append(frame);const child=frame.contentWindow;if(!child)throw Error('no frame window');localStorage.setItem('directory-key','one');"
);
api("webstorage").script(
  "dns-spoofing-attacks",
  `const f=document.createElement('iframe');f.onload=()=>{try{print(f.contentWindow?.localStorage.getItem('key'));}catch(e){if(e&&typeof e==='object'&&'name'in e)print(e.name);}};f.src='data:text/html,child';document.body.append(f);`,
  "SecurityError"
);
api("server-sent-events").check(
  "eventsource-push",
  "s.readyState===EventSource.CLOSED",
  true,
  "const s=new EventSource('data:text/event-stream,data%3Ax%0A%0A');s.close();"
);
api("worklets").script(
  "worklets-speculative",
  `const context=new OfflineAudioContext(1,128,44100);const module=URL.createObjectURL(new Blob(['registerProcessor("mono",class extends AudioWorkletProcessor { process(i,o){o[0][0].fill(0.5);return true;} });'],{type:'text/javascript'}));context.audioWorklet.addModule(module).then(()=>{new AudioWorkletNode(context,'mono').connect(context.destination);return context.startRendering();}).then(buffer=>print(buffer.getChannelData(0)[127]));`,
  0.5
);
parser.check(
  "the-execution-of-scripts-that-are-moving-across-multiple-documents",
  "window.count",
  1,
  `window.count=0;const script=document.createElement('script');script.textContent='window.count++';document.head.append(script);const other=document.implementation.createHTMLDocument('');other.head.append(script);document.head.append(script);`
);
semantics.element(
  "providing-users-with-a-means-to-follow-hyperlinks-created-using-the-link-element",
  "<link rel=next href='https://EXAMPLE.org:443/next'>",
  "el.href",
  "https://example.org/next"
);
