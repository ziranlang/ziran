import { api } from "./api.ts";

const canvas = api("canvas");
const context = `const surface=document.createElement('canvas');
surface.width=8; surface.height=8;
const ctx=surface.getContext('2d');`;

function draw(
  anchors: string,
  setup: string,
  expression: string,
  expected: string | number | boolean
) {
  canvas.check(anchors, expression, expected, context + "\n" + setup);
}

function pixel(anchors: string, setup: string, expected: string, x = 1, y = 1) {
  draw(anchors, setup, `ctx.getImageData(${x},${y},1,1).data.join(',')`, expected);
}

draw(
  "2dcontext introduction-6",
  "",
  "surface.getContext('2d') === ctx && ctx.canvas === surface",
  true
);
draw(
  "the-canvas-settings colour-spaces-and-colour-correction",
  "",
  "ctx.getContextAttributes().colorSpace",
  "srgb"
);
draw(
  "the-canvas-state",
  "ctx.lineWidth=3;ctx.save();ctx.lineWidth=7;ctx.restore();",
  "ctx.lineWidth",
  3
);
draw(
  "transformations",
  "ctx.translate(3,4);ctx.scale(2,2);",
  "ctx.getTransform().e",
  3
);
draw(
  "line-styles",
  "ctx.setLineDash([1,2,3]);",
  "ctx.getLineDash().join(',')",
  "1,2,3,1,2,3"
);
draw(
  "building-paths",
  "ctx.beginPath();ctx.rect(2,2,4,4);",
  "ctx.isPointInPath(3,3) && !ctx.isPointInPath(1,1)",
  true
);
draw(
  "path2d-objects",
  "const path=new Path2D('M0 0H5V5Z');",
  "ctx.isPointInPath(path,4,1)",
  true
);
draw(
  "fill-and-stroke-styles",
  "ctx.fillStyle='red';ctx.fillStyle='not-a-color';",
  "ctx.fillStyle",
  "#ff0000"
);
pixel(
  "drawing-rectangles-to-the-bitmap drawing-model examples",
  "ctx.fillStyle='lime';ctx.fillRect(0,0,3,3);",
  "0,255,0,255"
);
pixel(
  "drawing-paths-to-the-canvas",
  "ctx.rect(0,0,5,5);ctx.rect(1,1,3,3);ctx.fill('evenodd');",
  "0,0,0,0"
);
pixel(
  "compositing",
  "ctx.fillRect(0,0,5,5);ctx.globalCompositeOperation='destination-out';ctx.fillRect(1,1,3,3);",
  "0,0,0,0"
);
pixel(
  "shadows",
  "ctx.shadowColor='red';ctx.shadowOffsetX=4;ctx.fillRect(0,0,3,3);",
  "255,0,0,255",
  5
);
pixel("filters", "ctx.filter='invert(100%)';ctx.fillRect(0,0,4,4);", "255,255,255,255");
pixel(
  "pixel-manipulation premultiplied-alpha-and-the-2d-rendering-context",
  "const image=ctx.createImageData(1,1);image.data.set([255,0,0,128]);ctx.putImageData(image,1,1);",
  "255,0,0,128"
);
pixel(
  "drawing-images image-sources-for-2d-rendering-contexts image-smoothing",
  "ctx.fillStyle='blue';ctx.fillRect(0,0,1,1);ctx.imageSmoothingEnabled=false;ctx.drawImage(surface,0,0,1,1,0,0,8,8);",
  "0,0,255,255"
);
draw(
  "text-styles",
  "ctx.textAlign='center';ctx.textAlign='bogus';",
  "ctx.textAlign",
  "center"
);
draw(
  "drawing-text-to-the-bitmap",
  "ctx.font='8px sans-serif';ctx.fillText('I',0,7);",
  "ctx.getImageData(0,0,8,8).data.some(x=>x>0)",
  true
);
draw(
  "serialising-bitmaps-to-a-file security-with-canvas-elements",
  "ctx.fillRect(0,0,1,1);",
  "surface.toDataURL('image/png').startsWith('data:image/png;')",
  true
);
draw(
  "implementation-notes best-practices",
  "ctx.fillRect(0,0,8,8);surface.width=8;",
  "ctx.getImageData(1,1,1,1).data[3]",
  0
);
draw(
  "drawing-focus-rings-and-scrolling-paths-into-view",
  "const button=document.createElement('button');surface.append(button);ctx.rect(0,0,3,3);ctx.drawFocusIfNeeded(button);",
  "ctx.getImageData(0,0,1,1).data[3]",
  0
);
pixel(
  "working-with-externally-defined-svg-filters",
  `document.body.insertAdjacentHTML('beforeend','<svg><filter id="fade"><feFlood flood-color="red"/></filter></svg>');ctx.filter='url(#fade)';ctx.fillRect(0,0,4,4);`,
  "255,0,0,255"
);
canvas.check(
  "the-offscreencanvas-interface the-offscreen-2d-rendering-context",
  "ctx.getImageData(1,1,1,1).data[3]",
  255,
  "const ctx=new OffscreenCanvas(4,4).getContext('2d');ctx.fillRect(0,0,2,2);"
);
canvas.check(
  "the-imagebitmap-rendering-context the-imagebitmaprenderingcontext-interface",
  "bitmap.width",
  0,
  `const src=new OffscreenCanvas(4,4);src.getContext('2d').fillRect(0,0,2,2);const bitmap=src.transferToImageBitmap();new OffscreenCanvas(4,4).getContext('bitmaprenderer').transferFromImageBitmap(bitmap);`
);
const bitmap = api("imagebitmap-and-animations");
bitmap.check("the-imagedata-interface", "new ImageData(2,3).data.length", 24);
bitmap.script(
  "images-2 the-imagebitmap-interface",
  "createImageBitmap(new ImageData(8,4),1,1,3,2).then(image=>print(image.width*image.height));",
  6
);
bitmap.script(
  "animation-frames",
  "let count=0;const handle=requestAnimationFrame(()=>count++);cancelAnimationFrame(handle);requestAnimationFrame(()=>print(count));",
  0
);

const media = api("media");
for (const [anchors, expression, expected] of [
  ["network-states media-elements", "el.networkState", 0],
  ["ready-states", "el.readyState", 0],
  ["time-ranges", "el.buffered.length", 0],
  ["playing-the-media-resource", "el.paused", true],
  ["mime-types", "el.canPlayType('application/octet-stream')", ""],
  [
    "audiotracklist-and-videotracklist-objects media-resources-with-multiple-media-tracks",
    "el.audioTracks.length+el.videoTracks.length",
    0
  ],
  ["sourcing-in-band-text-tracks", "el.textTracks.length", 0],
  ["security-and-privacy-considerations", "el.crossOrigin === null", true],
  ["user-interface", "el.controls", false]
] as const) {
  media.element(anchors, "<video></video>", expression, expected);
}
media.element(
  "location-of-the-media-resource loading-the-media-resource",
  '<video preload=none><source src="data:video/mp4,"></video>',
  "el.firstChild.src",
  "data:video/mp4,"
);
media.element(
  "seeking offsets-into-the-media-resource",
  "<audio></audio>",
  "el.currentTime",
  2.5,
  "el.currentTime=2.5;"
);
media.element(
  "best-practices-for-authors-using-media-elements sourcing-out-of-band-text-tracks timed-text-tracks",
  "<video><track kind=captions srclang=es label=Hola></video>",
  "el.textTracks[0].language",
  "es"
);
media.element(
  "best-practices-for-metadata-text-tracks text-track-model",
  "<video></video>",
  "el.addTextTrack('metadata').mode",
  "hidden"
);
media.element(
  "text-track-api guidelines-for-exposing-cues-in-various-formats-as-text-track-cues",
  "<video></video>",
  "track.cues[0].text",
  "early",
  "const track=el.addTextTrack('captions');track.addCue(new VTTCue(5,6,'late'));track.addCue(new VTTCue(1,2,'early'));"
);
media.check("cue-events", "new VTTCue(0,1,'x').pauseOnExit", false);
media.check(
  "the-trackevent-interface",
  "new TrackEvent('addtrack',{track:t}).track===t",
  true,
  "const t=document.createElement('video').addTextTrack('chapters');"
);
media.script(
  "error-codes mediaevents best-practices-for-implementers-of-media-elements",
  "const video=document.createElement('video');video.onerror=()=>print(video.error.code);video.src='data:video/mp4,not-a-video';video.load();",
  4
);

const images = api("images");
// Small local SVGs with distinct intrinsic widths let us observe source selection
// without fetching a web page or assuming a particular screen pixel ratio.
const image = (width: number) =>
  `data:image/svg+xml,%3Csvg%20xmlns=%22http://www.w3.org/2000/svg%22%20width=%22${width}%22%20height=%222%22/%3E`;
const small = image(3),
  large = image(9);
images.script(
  "images decoding-images preparing-an-image-for-presentation",
  `const img=new Image();img.src='${small}';img.decode().then(()=>print(img.naturalWidth));`,
  3
);
images.script(
  "adaptive-images introduction-3 images-processing-model selecting-an-image-source",
  `const p=document.createElement('picture');p.innerHTML='<source media="(min-width:0px)" srcset="${large}"><img src="${small}">';document.body.append(p);const img=p.lastChild;img.decode().then(()=>print(img.currentSrc===p.firstChild.srcset));`,
  true
);
images.script(
  "srcset-attributes parsing-a-srcset-attribute creating-a-source-set-from-attributes",
  `const img=new Image();img.srcset='${small} 0w, ${large} 1x';img.decode().then(()=>print(img.naturalWidth));`,
  9
);
images.script(
  "parsing-a-sizes-attribute sizes-attributes normalizing-the-source-densities",
  `const img=new Image();img.sizes='(max-width:0px) 5px, 3px';img.srcset='${large} 9w';img.decode().then(()=>print(img.naturalWidth));`,
  3
);
images.script(
  "reacting-to-dom-mutations updating-the-image-data updating-the-source-set",
  `const img=new Image();img.src='${small}';img.decode().then(()=>{img.srcset='${large} 1x';return img.decode();}).then(()=>print(img.naturalWidth));`,
  9
);
images.script(
  "the-list-of-available-images",
  `const a=new Image();a.src='${small}';a.decode().then(()=>{const b=new Image();b.src=a.src;print(b.complete && b.naturalWidth===3);});`,
  true
);
const maps = api("image-maps");
maps.element(
  "image-maps authoring",
  "<map name=m><area shape=default href=#a><area href=#b></map>",
  "el.areas.length",
  2
);
maps.element(
  "image-map-processing-model",
  `<img usemap=#m width=30 height=30 src='${small}'><map name=m><area shape=rect coords='0,0,10,10' href=#a></map>`,
  "document.elementFromPoint(rect.x+4,rect.y+4)?.localName",
  "area",
  "const rect=el.getBoundingClientRect();"
);

const rendering = api("rendering");
// Inspect UA defaults and box geometry in an unstyled document. No browser
// rendering result is used to score the Ziran run.
for (const [anchors, markup, key, value] of [
  [
    "rendering introduction-17 the-css-user-agent-style-sheet-and-presentational-hints",
    "<div>text</div>",
    "display",
    "block"
  ],
  ["hidden-elements", "<p hidden>hidden</p>", "display", "none"],
  ["flow-content-3 non-replaced-elements", "<p>text</p>", "display", "block"],
  ["phrasing-content-3", "<strong>x</strong>", "fontWeight", "700"],
  ["sections-and-headings", "<section></section>", "display", "block"],
  ["lists", "<li>item</li>", "display", "list-item"],
  ["tables-2", "<table></table>", "display", "table"],
  ["the-hr-element-2", "<hr>", "display", "block"],
  ["bidi-rendering", "<bdo dir=rtl>x</bdo>", "direction", "rtl"],
  ["writing-mode", "<div dir=rtl></div>", "writingMode", "horizontal-tb"],
  ["links,-forms,-and-navigation", "<form></form>", "display", "block"],
  [
    "the-details-and-summary-elements",
    "<details><summary>S</summary>x</details>",
    "display",
    "block"
  ],
  ["the-fieldset-and-legend-elements", "<fieldset></fieldset>", "display", "block"],
  [
    "attributes-for-embedded-content-and-images images-3",
    "<img width=23>",
    "width",
    "23px"
  ],
  [
    "replaced-elements embedded-content-rendering-rules",
    "<canvas width=12 height=9></canvas>",
    "height",
    "9px"
  ],
  ["image-maps-2", "<area href=#x>", "display", "none"],
  ["interactive-media", "<audio></audio>", "display", "none"],
  ["editing-hosts", "<div contenteditable>text</div>", "display", "block"],
  [
    "widgets native-appearance-2 form-controls the-button-element-2",
    "<button>ok</button>",
    "appearance",
    "auto"
  ],
  ["the-marquee-element-2", "<marquee>x</marquee>", "overflowX", "hidden"],
  ["the-select-element-2", "<select><option>A</select>", "display", "inline-block"],
  ["the-textarea-element-2", "<textarea></textarea>", "whiteSpace", "pre-wrap"],
  ["the-meter-element-2", "<meter value=0.2></meter>", "display", "inline-block"],
  ["the-progress-element-2", "<progress></progress>", "display", "inline-block"]
]) {
  rendering.element(anchors, markup, `getComputedStyle(el).${key}`, value);
}
for (const [anchor, type] of Object.entries({
  "a-button": "submit",
  "a-checkbox-and-radio-button-widgets": "checkbox",
  "a-colour-well": "color",
  "a-file-upload-control": "file",
  "a-range-control": "range",
  "a-text-entry-widget": "text",
  "domain-specific-widgets": "date"
})) {
  rendering.element(
    `the-input-element-as-${anchor}`,
    `<input type=${type}>`,
    type === "file"
      ? "el.offsetWidth>0 && getComputedStyle(el,'::file-selector-button').display!=='none'"
      : "el.offsetWidth>0 && el.offsetHeight>0 && getComputedStyle(el).appearance==='auto'",
    true
  );
}
rendering.element(
  "button-layout",
  "<button style='width:80px;padding:4px'>ok</button>",
  "el.offsetWidth",
  80
);
rendering.check("the-page", "document.documentElement.clientWidth>0", true);
rendering.check("print-media", "matchMedia('print').matches", false);
rendering.element(
  "frames-and-framesets",
  "<iframe width=55></iframe>",
  "el.clientWidth",
  55
);
rendering.element(
  "text-rendered-in-native-user-interfaces the-title-attribute-2",
  "<span title='A&#10;B'></span>",
  "el.title.split('\\n').length",
  2
);

// Authoring recommendations have no accessibility-tree API in this parser.
// Verify the alternatives supplied by each example through the actual IDL
// getter, distinguishing a missing alternative from an explicitly empty one.
for (const [anchors, markup, expected] of [
  [
    "alt general-guidelines a-key-part-of-the-content",
    '<figure><img alt="Route A &amp; B"><figcaption>Map</figcaption></figure>',
    "Route A & B"
  ],
  [
    "a-link-or-button-containing-nothing-but-the-image",
    '<button><img alt="Save"></button>',
    "Save"
  ],
  [
    "a-phrase-or-paragraph-with-an-alternative-graphical-representation:-charts,-diagrams,-graphs,-maps,-illustrations",
    '<figure><img alt="Sales doubled from 3 to 6"></figure>',
    "Sales doubled from 3 to 6"
  ],
  [
    "a-short-phrase-or-label-with-an-alternative-graphical-representation:-icons,-logos",
    '<span><img alt="Error"> Retry</span>',
    "Error"
  ],
  [
    "text-that-has-been-rendered-to-a-graphic-for-typographical-effect",
    '<h1><img alt="Caf&#233;"></h1>',
    "Café"
  ],
  [
    "a-purely-decorative-image-that-doesn't-add-any-information ancillary-images",
    '<p>Text<img alt=""></p>',
    ""
  ],
  [
    "a-graphical-representation-of-some-of-the-surrounding-text",
    '<p>Rain<img alt=""> expected</p>',
    ""
  ],
  [
    "a-group-of-images-that-form-a-single-larger-picture-with-links",
    '<a href="#n"><img alt="North"></a><a href="#s"><img alt="South"></a>',
    "North|South"
  ],
  [
    "a-group-of-images-that-form-a-single-larger-picture-with-no-links",
    '<div><img alt="Panorama"><img alt=""></div>',
    "Panorama|"
  ],
  ["an-image-not-intended-for-the-user", '<img width=1 height=1 alt="">', ""],
  [
    "an-image-in-an-e-mail-or-private-document-intended-for-a-specific-person-who-is-known-to-be-able-to-view-images",
    '<img src="data:,">',
    "(missing)"
  ],
  [
    "guidance-for-markup-generators guidance-for-conformance-checkers",
    '<img><img alt=""><img alt="A &amp; B">',
    "(missing)||A & B"
  ]
]) {
  images.element(
    anchors,
    markup,
    `Array.from(host.querySelectorAll('img'),img=>img.hasAttribute('alt')?img.alt:'(missing)').join('|')`,
    expected
  );
}
images.script(
  "reacting-to-environment-changes",
  `const frame=document.createElement('iframe');frame.width=100;document.body.append(frame);const doc=frame.contentDocument;doc.body.innerHTML='<picture><source media="(min-width:200px)" srcset="${large}"><img src="${small}"></picture>';const img=doc.querySelector('img');img.onload=()=>{if(img.naturalWidth===3)frame.width=300;else print(img.naturalWidth);};`,
  9
);
media.element(
  "identifying-a-track-kind-through-a-url selecting-specific-audio-and-video-tracks-declaratively",
  "<video preload=none src='data:video/mp4,#track=audio-en'></video>",
  "new URL(el.src).hash",
  "#track=audio-en"
);
rendering.script(
  "margin-collapsing-quirks",
  `const frame=document.createElement('iframe');frame.onload=()=>print(frame.contentDocument.compatMode);frame.src=URL.createObjectURL(new Blob(['<p>First</p>'],{type:'text/html'}));document.body.append(frame);`,
  "BackCompat"
);
rendering.script(
  "unstyled-xml-documents",
  `const f=document.createElement('iframe');f.onload=()=>print(f.contentDocument.documentElement.nodeName);f.src=URL.createObjectURL(new Blob(['<Root/>'],{type:'application/xml'}));document.body.append(f);`,
  "Root"
);
