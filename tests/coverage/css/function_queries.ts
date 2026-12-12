import { declaration } from "./queries.ts";

// Keep each function in a declaration that admits it. The qualified names
// disambiguate Webref entries with different grammars (e.g. clip vs shapes).
const samples: [string, string, string, string][] = [
  ["alpha()", "color", "alpha(from red / .4)", "alpha(from red / 3px)"],
  ["anchor()", "left", "anchor(--pin right, 4px)", "anchor(--pin diagonal, 4px)"],
  [
    "anchor-size()",
    "width",
    "anchor-size(--pin width, 10px)",
    "anchor-size(--pin depth, 10px)"
  ],
  ["attr()", "content", 'attr(title, "untitled")', "attr(12)"],
  ["calc-mix()", "width", "calc-mix(1px 40%, 4px 60%)", "calc-mix(1px 40%, 4deg 60%)"],
  [
    "calc-size()",
    "width",
    "calc-size(auto, size + 1em)",
    "calc-size(auto, size + 1deg)"
  ],
  [
    "color-layers()",
    "color",
    "color-layers(multiply, red, blue)",
    "color-layers(multiply, red, 2em)"
  ],
  ["content()", "bookmark-label", "content(text)", "content(footer)"],
  [
    "contrast-color()",
    "color",
    "contrast-color(white tbd-bg)",
    "contrast-color(10px tbd-bg)"
  ],
  ["counter()", "content", "counter(chapter, decimal)", "counter(3, decimal)"],
  [
    "counters()",
    "content",
    'counters(section, ".", decimal)',
    "counters(section, 2, decimal)"
  ],
  [
    "cross-fade()",
    "background-image",
    "cross-fade(url(a.png) 30%, url(b.png))",
    "cross-fade(2px, url(b.png))"
  ],
  ["device-cmyk()", "color", "device-cmyk(0 50% 1 0 / .8)", "device-cmyk(0 1 0)"],
  [
    "dynamic-range-limit-mix()",
    "dynamic-range-limit",
    "dynamic-range-limit-mix(standard 25%, no-limit 75%)",
    "dynamic-range-limit-mix(standard 5px)"
  ],
  ["element()", "background-image", "element(#logo)", "element(.logo)"],
  ["env()", "padding-top", "env(safe-area-inset-top, 2px)", "env(2px)"],
  ["fade() for text-overflow", "text-overflow", "fade(1em)", "fade(1s)"],
  [
    "filter()",
    "background-image",
    "filter(url(a.png), blur(1px))",
    "filter(url(a.png), blur(4deg))"
  ],
  ["ictcp()", "color", "ictcp(.5 .1 .2)", "ictcp(.5 .1)"],
  ["ident()", "animation-name", 'ident("slide" 2)', "ident(3px)"],
  ["if()", "width", "if(supports(display: grid): 10px; else: 2px)", "if(else 2px)"],
  ["image()", "background-image", "image(rtl url(icon.png), blue)", "image(123, red)"],
  [
    "image-set()",
    "background-image",
    'image-set("a.png" 1x, "b.png" 2x)',
    'image-set("a.png" 1px)'
  ],
  ["inherit()", "color", "inherit(--ink, blue)", "inherit(ink, blue)"],
  ["jzazbz()", "color", "jzazbz(.4 0 .02 / .5)", "jzazbz(.4 0 .02 .5)"],
  ["jzczhz()", "color", "jzczhz(.4 .05 30deg)", "jzczhz(.4 .05 2px)"],
  ["leader()", "content", "leader(dotted)", "leader(dashed)"],
  ["light-dark()", "color", "light-dark(navy, skyblue)", "light-dark(navy)"],
  ["paint()", "background-image", "paint(checker, blue)", "paint(5, blue)"],
  [
    "palette-mix()",
    "font-palette",
    "palette-mix(in oklab, light 25%, dark)",
    "palette-mix(in oklab, dark 4px)"
  ],
  ["pointer()", "animation-timeline", "pointer(root x)", "pointer(root z)"],
  ["random()", "width", "random(10px, 20px, 2px)", "random(10px, 2s)"],
  [
    "random-item()",
    "color",
    "random-item(--theme, red, blue)",
    "random-item(3px, red, blue)"
  ],
  ["ray()", "offset-path", "ray(45deg closest-side contain)", "ray(4px closest-side)"],
  ["rect() for clip", "clip", "rect(1px, 20px, 30px, auto)", "rect(1px, 20px, auto)"],
  ["running()", "position", "running(header)", "running(1)"],
  ["scroll()", "animation-timeline", "scroll(root block)", "scroll(root self)"],
  [
    "sibling-count()",
    "opacity",
    "calc(1 / sibling-count())",
    "calc(1 / sibling-count(2))"
  ],
  ["sibling-index()", "order", "sibling-index()", "sibling-index(1)"],
  ["snap-block() for float", "float", "snap-block(2em, end)", "snap-block(2em, left)"],
  [
    "snap-inline() for float",
    "float",
    "snap-inline(1em, right)",
    "snap-inline(1em, start)"
  ],
  ["src()", "background-image", 'src("image.png")', "src(42)"],
  ["string()", "content", "string(title, first)", "string(title, middle)"],
  [
    "stripes()",
    "border-top-color",
    "stripes(red 1px, blue 2fr)",
    "stripes(red 1deg, blue)"
  ],
  ["symbols()", "list-style-type", 'symbols(cyclic "a" "b")', "symbols(cyclic 2)"],
  [
    "target-counter()",
    "content",
    "target-counter(url(#intro), page)",
    "target-counter(url(#intro), 7)"
  ],
  [
    "target-counters()",
    "content",
    'target-counters(url(#intro), section, ".")',
    "target-counters(url(#intro), section, 7)"
  ],
  [
    "target-text()",
    "content",
    "target-text(url(#intro), before)",
    "target-text(url(#intro), footer)"
  ],
  [
    "transform-mix()",
    "transform",
    "transform-mix(rotate(0deg) 25%, rotate(60deg) 75%)",
    "transform-mix(rotate(0deg) 25px)"
  ],
  [
    "type() for attr()",
    "width",
    "attr(data-w type(<length>), 0px)",
    "attr(data-w type(<bogus>), 0px)"
  ],
  [
    "type() for image-set()",
    "background-image",
    'image-set("a.png" type("image/png"))',
    'image-set("a.png" type(2))'
  ],
  ["url()", "background-image", 'url("tile.png")', 'url("tile.png" 2px)'],
  ["view()", "animation-timeline", "view(inline 5% 10%)", "view(inline block)"],
  [
    "wcag2() for contrast-color()",
    "color",
    "contrast-color(white tbd-bg wcag2(aa large))",
    "contrast-color(white tbd-bg wcag2(4px))"
  ]
];

const filters: [string, string, string][] = [
  ["blur", "3px", "3%"],
  ["brightness", "120%", "120px"],
  ["contrast", "1.2", "1.2s"],
  ["drop-shadow", "navy 2px 3px 4px", "navy 2px"],
  ["grayscale", ".7", "1deg"],
  ["hue-rotate", ".5turn", "50%"],
  ["invert", "75%", "75deg"],
  ["opacity", ".4", "4px"],
  ["saturate", "130%", "1 2"],
  ["sepia", "1", "1em"]
];

const shapes: [string, string, string][] = [
  ["circle", "40% at center", "20px 20px"],
  ["ellipse", "20% 40% at left top", "20%"],
  ["inset", "2px 10% round 4px", "2px round 1deg"],
  ["path", 'evenodd, "M0 0 L10 0 L5 5 Z"', "evenodd, 2px"],
  ["polygon", "0 0, 100% 0, 50% 100%", "0 0, 50%, 100% 0"],
  ["rect", "0 90% 100% auto", "0 90% auto"],
  ["shape", "from 0 0, line to 100% 100%, close", "from 0 0, line 100% 100%"],
  ["xywh", "5px 6px 50% 20%", "5px 6px -1px 20%"]
];

const transforms: [string, string, string][] = [
  ["matrix() for transform", "1,0,0,1,12,8", "1,0,0,1,12"],
  ["matrix3d()", "1,0,0,0, 0,1,0,0, 0,0,1,0, 4,5,6,1", "1,0,0,1,4,5"],
  ["perspective()", "500px", "-2px"],
  ["rotate() for transform", "90deg", "90px"],
  ["rotate3d()", "1,0,0,30deg", "1,0,30deg"],
  ["rotateX()", "45deg", "45"],
  ["rotateY()", ".25turn", "25%"],
  ["rotateZ()", "1rad", "1px"],
  ["scale()", "50%,150%", "50%,150%,90%"],
  ["scale() for transform", "1.5,2", "1.5 2"],
  ["scale3d()", "1,2,.5", "1,2"],
  ["scaleX()", "80%", "80px"],
  ["scaleX() for transform", "1.5", "1,2"],
  ["scaleY()", "125%", "125deg"],
  ["scaleY() for transform", "-1", "1 2"],
  ["scaleZ()", ".25", "1s"],
  ["skew() for transform", "15deg,5deg", "15deg,5px"],
  ["skewX() for transform", "30deg", "30px"],
  ["skewY() for transform", ".1turn", "10%"],
  ["translate() for transform", "2em,50%", "2em,50%,3px"],
  ["translate3d()", "10%,20%,30px", "10%,20%,30%"],
  ["translateX() for transform", "25%", "25deg"],
  ["translateY() for transform", "4em", "4s"],
  ["translateZ()", "8px", "8%"]
];

const events = [
  "change",
  "click",
  "dblclick",
  "focusin",
  "focusout",
  "input",
  "pointerdown",
  "pointerenter",
  "pointerleave",
  "pointerup"
];

function call(name: string, property: string, valid: string, invalid: string) {
  const fn = name.slice(0, name.indexOf("("));
  return declaration(
    `functions/${name}`,
    property,
    `${fn}(${valid})`,
    `${fn}(${invalid})`
  );
}

export const functionQueries = [
  ...samples.map(([name, property, valid, invalid]) =>
    declaration(`functions/${name}`, property, valid, invalid)
  ),
  ...filters.map(([name, valid, invalid]) =>
    call(`${name}() for filter`, "filter", valid, invalid)
  ),
  ...shapes.map(([name, valid, invalid]) =>
    call(`${name}() for <basic-shape>`, "clip-path", valid, invalid)
  ),
  ...transforms.map(([name, valid, invalid]) =>
    call(name, "transform", valid, invalid)
  ),
  ...events.map((name) => call(`${name}()`, "event-trigger-source", "", "1")),
  call("keypress() for <event-function>", "event-trigger-source", '"Enter"', "2")
];
