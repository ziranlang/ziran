import type { browserProbes } from "./browser.ts";

type Browser = ReturnType<typeof browserProbes>;
// Keep the viewBox and viewport the same size. Compare screen coordinates
// relative to the root, independently of the host's body margins.
const root = `const ns='http://www.w3.org/2000/svg';const svg=document.createElementNS(ns,'svg');svg.setAttribute('width','200');svg.setAttribute('height','100');svg.setAttribute('viewBox','0 0 200 100');document.body.appendChild(svg);`;
const element = (tag: string) =>
  root + `const n=document.createElementNS(ns,'${tag}');svg.appendChild(n);`;
const rect =
  element("rect") +
  `n.setAttribute('x','10');n.setAttribute('y','20');n.setAttribute('width','30');n.setAttribute('height','40');n.setAttribute('stroke','red');n.setAttribute('stroke-width','4');`;
const text =
  element("text") +
  `n.setAttribute('x','5');n.setAttribute('y','32');n.setAttribute('font-family','monospace');n.textContent='ABCD';`;
const reject = (op: string) =>
  `try{${op};print('accepted');}catch(e){print((e as Error).name);}`;

export function svgGeometry(browser: Browser) {
  geometry(browser);
  viewport(browser);
  typography(browser);
  attributes(browser);
}

function geometry({ group }: Browser) {
  const path = element("path") + `n.setAttribute('d','M10 10 L40 50 H70');`;
  for (const [type, setup] of [
    ["SVGGeometryElement", rect],
    ["SVGPathElement", path]
  ]) {
    group(type, setup, {
      getTotalLength: `print(n.getTotalLength());n.setAttribute('${type === "SVGPathElement" ? "d" : "width"}','${type === "SVGPathElement" ? "M0 0 L6 8" : "50"}');print(n.getTotalLength());`,
      getPointAtLength: `for(const d of [-2,0,25,60,999]){const pt=n.getPointAtLength(d);print(Math.round(pt.x),Math.round(pt.y));}`,
      pathLength: `const length=n.pathLength;print(length.baseVal);n.setAttribute('pathLength','50');print(length.animVal,n.getTotalLength());length.baseVal=12;print(n.getAttribute('pathLength'));`
    });
  }
  group("SVGGeometryElement", rect, {
    isPointInFill: `print(n.isPointInFill({x:20,y:30}),n.isPointInFill({x:9,y:20}),n.isPointInFill({x:10,y:20}));`,
    isPointInStroke: `print(n.isPointInStroke({x:11,y:30}),n.isPointInStroke({x:20,y:30}));n.setAttribute('stroke-width','24');print(n.isPointInStroke({x:20,y:30}));`
  });
  const transform = rect + `n.setAttribute('transform','translate(12 6) scale(2 3)');`;
  group("SVGGraphicsElement", transform, {
    getBBox: `const box=n.getBBox();print(box.x,box.y,box.width,box.height);n.setAttribute('width','70');print(box.width,n.getBBox().width);`,
    getCTM: `const m=n.getCTM()!;print(m.a,m.b,m.c,m.d,m.e,m.f);`,
    getScreenCTM: `const m=n.getScreenCTM()!,base=svg.getScreenCTM()!;print(m.a,m.d,m.e-base.e,m.f-base.f);`,
    transform: `const list=n.transform.baseVal;print(list.numberOfItems,list.getItem(0).matrix.e);const t=list.consolidate()!;print(list.numberOfItems,t.matrix.a,t.matrix.f);`
  });
}

function viewport({ group, run }: Browser) {
  const region =
    rect +
    `const area=svg.createSVGRect();area.x=5;area.y=15;area.width=45;area.height=55;`;
  for (const key of ["checkEnclosure", "checkIntersection"]) {
    run(
      "SVGSVGElement." + key,
      region +
        `print(svg.${key}(n,area));area.width=10;print(svg.${key}(n,area));area.x=100;print(svg.${key}(n,area));`
    );
  }
  for (const key of ["getEnclosureList", "getIntersectionList"]) {
    run(
      "SVGSVGElement." + key,
      region +
        `const a=svg.${key}(area,null);print(a.length,a[0]===n);area.width=10;print(svg.${key}(area,null).length);area.x=100;print(svg.${key}(area,null).length);`
    );
  }
  group("SVGSVGElement", rect, {
    currentScale: `print(svg.currentScale);svg.currentScale=2;print(svg.currentScale,svg.getScreenCTM()!.a);`,
    currentTranslate: `const p=svg.currentTranslate;print(p.x,p.y);print(Reflect.set(p,'x',15),Reflect.set(p,'y',-3));print(svg.currentTranslate.x,svg.currentTranslate.y);`,
    getElementById: `n.id='inside';print(svg.getElementById('inside')===n);n.id='changed';print(svg.getElementById('inside'),svg.getElementById('changed')===n);`,
    animationsPaused: `print(svg.animationsPaused());svg.pauseAnimations();print(svg.animationsPaused());svg.unpauseAnimations();print(svg.animationsPaused());`,
    pauseAnimations: `svg.pauseAnimations();svg.pauseAnimations();print(svg.animationsPaused());svg.unpauseAnimations();print(svg.animationsPaused());`,
    unpauseAnimations: `svg.pauseAnimations();svg.unpauseAnimations();svg.unpauseAnimations();print(svg.animationsPaused());`,
    getCurrentTime: `svg.pauseAnimations();svg.setCurrentTime(1.25);print(svg.getCurrentTime());svg.setCurrentTime(0);print(svg.getCurrentTime());`,
    setCurrentTime: `svg.pauseAnimations();svg.setCurrentTime(-1);print(svg.getCurrentTime());svg.setCurrentTime(2.5);print(svg.getCurrentTime());`,
    forceRedraw: `n.setAttribute('width','45');print(svg.forceRedraw(),n.getBBox().width);`,
    suspendRedraw: `const handle=svg.suspendRedraw(100);print(typeof handle,handle>=0);svg.unsuspendRedraw(handle);`,
    unsuspendRedraw: `const h=svg.suspendRedraw(0);print(svg.unsuspendRedraw(h));${reject("svg.unsuspendRedraw(999)")}`,
    unsuspendRedrawAll: `svg.suspendRedraw(10);svg.suspendRedraw(20);print(svg.unsuspendRedrawAll(),n.getBBox().height);`
  });
  run(
    "SVGSVGElement.deselectAll",
    text +
      `n.selectSubString(0,2);print(window.getSelection()!.toString());svg.deselectAll();print(window.getSelection()!.isCollapsed);`
  );
  const anim =
    rect +
    `svg.pauseAnimations();svg.setCurrentTime(0);const a=document.createElementNS(ns,'animate');a.setAttribute('attributeName','x');a.setAttribute('from','0');a.setAttribute('to','80');a.setAttribute('dur','4s');a.setAttribute('begin','indefinite');n.appendChild(a);`;
  group("SVGAnimationElement", anim, {
    targetElement: `print(a.targetElement===n);n.removeChild(a);print(a.targetElement===n);`,
    beginElement: `a.beginElement();svg.setCurrentTime(1);print(n.x.animVal.value,n.x.baseVal.value);`,
    beginElementAt: `a.beginElementAt(1);svg.setCurrentTime(0.5);print(n.x.animVal.value);svg.setCurrentTime(2);print(n.x.animVal.value);`,
    endElement: `a.beginElement();svg.setCurrentTime(1);print(n.x.animVal.value);a.endElement();svg.setCurrentTime(2);print(n.x.animVal.value);`,
    endElementAt: `a.beginElement();a.endElementAt(2);svg.setCurrentTime(1);print(n.x.animVal.value);svg.setCurrentTime(3);print(n.x.animVal.value);`,
    getCurrentTime: `a.beginElementAt(1);svg.setCurrentTime(2.5);print(a.getCurrentTime(),svg.getCurrentTime());`,
    getStartTime: `${reject("a.getStartTime()")}a.beginElementAt(1);svg.setCurrentTime(2);print(a.getStartTime());`,
    getSimpleDuration: `print(a.getSimpleDuration());a.setAttribute('dur','indefinite');${reject("a.getSimpleDuration()")}`
  });
}

function typography({ group, run }: Browser) {
  group("SVGTextContentElement", text, {
    getNumberOfChars: `print(n.getNumberOfChars());n.textContent='A  B';print(n.getNumberOfChars());`,
    getComputedTextLength: `const before=n.getComputedTextLength();n.textContent='ABCDABCD';print(before>0,Math.abs(n.getComputedTextLength()-2*before)<1);`,
    getSubStringLength: `const len=n.getSubStringLength(0,2);print(len>0,len<n.getComputedTextLength(),n.getSubStringLength(2,100)===n.getSubStringLength(2,2));${reject("n.getSubStringLength(9,1)")}`,
    getStartPositionOfChar: `const p=n.getStartPositionOfChar(0);print(p.x,p.y,n.getStartPositionOfChar(1).x>p.x);${reject("n.getStartPositionOfChar(4)")}`,
    getEndPositionOfChar: `const p=n.getEndPositionOfChar(0);print(p.x>5,p.y,n.getEndPositionOfChar(2).x>p.x);${reject("n.getEndPositionOfChar(4)")}`,
    getExtentOfChar: `const box=n.getExtentOfChar(2);print(box.width>0,box.height>0,box.x>5,box.y<32);${reject("n.getExtentOfChar(4)")}`,
    getRotationOfChar: `n.setAttribute('rotate','10 20');print(n.getRotationOfChar(0),n.getRotationOfChar(1),n.getRotationOfChar(3));${reject("n.getRotationOfChar(4)")}`,
    getCharNumAtPosition: `const box=n.getExtentOfChar(1);const p=svg.createSVGPoint();p.x=box.x+box.width/2;p.y=box.y+box.height/2;print(n.getCharNumAtPosition(p));p.x=-100;print(n.getCharNumAtPosition(p));`,
    selectSubString: `n.selectSubString(1,2);print(window.getSelection()!.toString());${reject("n.selectSubString(6,2)")}`,
    textLength: `n.setAttribute('textLength','60');print(n.textLength.baseVal.value);n.textLength.baseVal.value=40;print(n.getAttribute('textLength'));`
  });
  for (const key of ["x", "y", "dx", "dy", "rotate"]) {
    run(
      "SVGTextPositioningElement." + key,
      text +
        `n.setAttribute('${key}','3 5 7');const list=n.${key}.baseVal;print(list.numberOfItems,list.getItem(1).value);list.removeItem(0);print(n.${key}.animVal.numberOfItems,list.getItem(0).value);`
    );
  }
}

function attributes({ run, group }: Browser) {
  group("SVGElement", rect, {
    className: `n.setAttribute('class','one two');print(n.className.baseVal,n.className.animVal);n.className.baseVal='three';print(n.classList.contains('three'));`,
    ownerSVGElement: `print(n.ownerSVGElement===svg,svg.ownerSVGElement);n.remove();print(n.ownerSVGElement);`,
    viewportElement: `print(n.viewportElement===svg);const nested=document.createElementNS(ns,'svg');svg.appendChild(nested);nested.appendChild(n);print(n.viewportElement===nested);`
  });
  group("SVGAElement", element("a"), {
    relList: `n.setAttribute('rel','next prev next');print(n.relList.length,n.relList.contains('next'));n.relList.remove('prev');print(n.getAttribute('rel'));`,
    target: `n.target.baseVal='_blank';print(n.getAttribute('target'),n.target.animVal);n.removeAttribute('target');print(n.target.baseVal.length);`
  });
  run(
    "SVGURIReference.href",
    element("use") +
      `n.setAttributeNS('http://www.w3.org/1999/xlink','xlink:href','#one');print(n.href.baseVal);n.setAttribute('href','#two');print(n.href.animVal);n.removeAttribute('href');print(n.href.baseVal);`
  );
  for (const [name, tag, attr] of [
    ["SVGGradientElement", "linearGradient", "gradientTransform"],
    ["SVGPatternElement", "pattern", "patternTransform"],
    ["SVGClipPathElement", "clipPath", "transform"]
  ]) {
    run(
      name + "." + attr,
      element(tag) +
        `n.setAttribute('${attr}','translate(4 6) scale(2)');const l=n.${attr}.baseVal;print(l.numberOfItems,l.getItem(0).matrix.f);l.consolidate();print(l.numberOfItems,l.getItem(0).matrix.a);`
    );
  }
  for (const [name, tag] of [
    ["SVGImageElement", "image"],
    ["SVGFEImageElement", "feImage"]
  ]) {
    run(
      name + ".preserveAspectRatio",
      element(tag) +
        `const p=n.preserveAspectRatio.baseVal;print(p.align,p.meetOrSlice);n.setAttribute('preserveAspectRatio','xMinYMin slice');print(p.align,p.meetOrSlice);`
    );
  }
  run(
    "SVGImageElement.crossOrigin",
    element("image") +
      `print(n.crossOrigin);n.crossOrigin='use-credentials';print(n.getAttribute('crossorigin'));n.crossOrigin=null;print(n.hasAttribute('crossorigin'));`
  );
  run(
    "SVGStopElement.offset",
    element("stop") +
      `n.setAttribute('offset','75%');print(n.offset.baseVal,n.offset.animVal);n.offset.baseVal=0.5;print(n.getAttribute('offset'));`
  );
  run(
    "SVGStyleElement.disabled",
    element("style") +
      `n.textContent='rect {fill:red}';print(n.disabled);n.disabled=true;print(n.disabled,n.sheet!.disabled);`
  );
  group("SVGMarkerElement", element("marker"), {
    orientAngle: `n.setAttribute('orient','45deg');print(n.orientAngle.baseVal.value,n.orientAngle.animVal.value);`,
    orientType: `n.setAttribute('orient','auto');print(n.orientType.baseVal);n.setAttribute('orient','45');print(n.orientType.animVal);`,
    setOrientToAngle: `const a=svg.createSVGAngle();a.value=35;n.setOrientToAngle(a);print(n.orientAngle.baseVal.value,n.orientType.baseVal);`,
    setOrientToAuto: `n.setAttribute('orient','30');n.setOrientToAuto();print(n.getAttribute('orient'),n.orientType.baseVal);`
  });
}
