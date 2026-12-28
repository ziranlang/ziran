import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = ReturnType<typeof browserProbes>;

export function svg(p: Probes) {
  const browser = browserProbes(p);
  svgValues(browser);
  svgLists(browser);
  svgAttributes(browser);
}

const root = `const ns='http://www.w3.org/2000/svg';const svg=document.createElementNS(ns,'svg');`;
const error = (op: string) =>
  `try{${op};print('accepted')}catch(e){if(e instanceof DOMException)print(e.name);else print(e instanceof TypeError)}`;

function identity({ run }: Browser, type: string, setup: string) {
  run(
    type,
    setup +
      `print(v instanceof ${type},Object.prototype.toString.call(v));${error("new " + type + "()")}`
  );
  run(
    type + ".prototype",
    setup +
      `print(Object.getPrototypeOf(v)===${type}.prototype,${type}.prototype.constructor===${type});`
  );
}

function svgValues(browser: Browser) {
  const { run, group } = browser;
  const el = (tag: string) =>
    root + `const el=document.createElementNS(ns,'${tag}');svg.appendChild(el);`;
  function constants(type: string, prefix: string, keys: string) {
    for (const k of keys.split(" ")) {
      const key = prefix + k;
      run(
        type + "." + key,
        `const a=Object.getOwnPropertyDescriptor(${type},'${key}')!;const b=Object.getOwnPropertyDescriptor(${type}.prototype,'${key}')!;print(${type}.${key},${type}.prototype.${key},a.enumerable,a.writable,a.configurable,b.enumerable,b.writable,b.configurable);`
      );
    }
  }
  const angle = root + `const v=svg.createSVGAngle();`,
    length = root + `const v=svg.createSVGLength();`,
    transform = root + `const v=svg.createSVGTransform();`,
    ratio = root + `const v=svg.preserveAspectRatio.baseVal;`;
  for (const [type, setup] of Object.entries({
    SVGLength: length,
    SVGAngle: angle,
    SVGNumber: root + "const v=svg.createSVGNumber();",
    SVGTransform: transform,
    SVGPreserveAspectRatio: ratio
  })) {
    identity(browser, type, setup);
  }
  constants("SVGAngle", "SVG_ANGLETYPE_", "UNKNOWN UNSPECIFIED DEG RAD GRAD");
  constants(
    "SVGLength",
    "SVG_LENGTHTYPE_",
    "UNKNOWN NUMBER PERCENTAGE EMS EXS PX CM MM IN PT PC"
  );
  constants(
    "SVGTransform",
    "SVG_TRANSFORM_",
    "UNKNOWN MATRIX TRANSLATE SCALE ROTATE SKEWX SKEWY"
  );
  constants(
    "SVGPreserveAspectRatio",
    "SVG_PRESERVEASPECTRATIO_",
    "UNKNOWN NONE XMINYMIN XMIDYMIN XMAXYMIN XMINYMID XMIDYMID XMAXYMID XMINYMAX XMIDYMAX XMAXYMAX"
  );
  constants("SVGPreserveAspectRatio", "SVG_MEETORSLICE_", "UNKNOWN MEET SLICE");
  group("SVGSVGElement", root, {
    createSVGLength: `const a=svg.createSVGLength();print(a.value,a.valueAsString,a.unitType,a===svg.createSVGLength());`,
    createSVGNumber: `const a=svg.createSVGNumber();print(a.value,a===svg.createSVGNumber());`,
    createSVGAngle: `const a=svg.createSVGAngle();print(a.value,a.valueAsString,a.unitType,a===svg.createSVGAngle());`,
    createSVGPoint: `const a=svg.createSVGPoint();print(a.x,a.y,a===svg.createSVGPoint());a.x=3;a.y=5;const m=svg.createSVGMatrix();m.e=-6;const b=a.matrixTransform(m);print(b.x,b.y,a.x,b===a);`,
    createSVGRect: `const a=svg.createSVGRect();print(a.x,a.y,a.width,a.height,a===svg.createSVGRect());a.width=9;print(a.width);`,
    createSVGMatrix: `const a=svg.createSVGMatrix();print(a.a,a.b,a.c,a.d,a.e,a.f,a===svg.createSVGMatrix());const b=a.translate(3,4).scale(2);print(a.e,b.a,b.d,b.e,b.f);`,
    createSVGTransform: `const a=svg.createSVGTransform();print(a.type,a.angle,a.matrix.a,a.matrix.d,a===svg.createSVGTransform());`,
    createSVGTransformFromMatrix: `const m=svg.createSVGMatrix();m.e=5;const a=svg.createSVGTransformFromMatrix(m);m.e=3;print(a.type,a.matrix.e,a.matrix===m);`
  });
  run(
    "SVGNumber.value",
    root +
      `const v=svg.createSVGNumber();v.value=-4.5;print(v.value);${error("v.value=Infinity")}print(v.value);`
  );
  group("SVGLength", length, {
    unitType: `print(v.unitType);v.valueAsString='50%';print(v.unitType);v.valueAsString='2.5em';print(v.unitType);`,
    value: `v.valueAsString='1in';print(v.value);v.value=192;print(v.valueInSpecifiedUnits,v.valueAsString);`,
    valueAsString: `v.valueAsString='-2.5px';print(v.valueAsString,v.value);${error("v.valueAsString='bad'")}print(v.valueAsString);`,
    valueInSpecifiedUnits: `v.valueAsString='2pc';print(v.value);v.valueInSpecifiedUnits=3;print(v.valueAsString,v.value);`,
    convertToSpecifiedUnits: `v.valueAsString='2in';v.convertToSpecifiedUnits(SVGLength.SVG_LENGTHTYPE_PT);print(v.valueInSpecifiedUnits,v.valueAsString,v.value);${error("v.convertToSpecifiedUnits(0)")}`,
    newValueSpecifiedUnits: `v.newValueSpecifiedUnits(SVGLength.SVG_LENGTHTYPE_MM,25.4);print(v.unitType,v.valueAsString,Math.round(v.value));${error("v.newValueSpecifiedUnits(99,2)")}`
  });
  group("SVGAngle", angle, {
    unitType: `print(v.unitType);v.valueAsString='12rad';print(v.unitType);v.valueAsString='-4grad';print(v.unitType);`,
    value: `v.valueAsString='100grad';print(v.value);v.value=180;print(v.valueInSpecifiedUnits,v.valueAsString);`,
    valueAsString: `v.valueAsString='-12.5deg';print(v.valueAsString,v.value);${error("v.valueAsString='10px'")}print(v.valueAsString);`,
    valueInSpecifiedUnits: `v.valueAsString='1rad';v.valueInSpecifiedUnits=2;print(v.valueAsString,Math.round(v.value*100));`,
    convertToSpecifiedUnits: `v.valueAsString='180deg';v.convertToSpecifiedUnits(SVGAngle.SVG_ANGLETYPE_GRAD);print(v.valueInSpecifiedUnits,v.valueAsString,v.value);${error("v.convertToSpecifiedUnits(0)")}`,
    newValueSpecifiedUnits: `v.newValueSpecifiedUnits(SVGAngle.SVG_ANGLETYPE_RAD,Math.PI);print(v.unitType,Math.round(v.value));${error("v.newValueSpecifiedUnits(99,2)")}`
  });
  group("SVGPreserveAspectRatio", ratio, {
    align: `print(v.align);v.align=SVGPreserveAspectRatio.SVG_PRESERVEASPECTRATIO_XMAXYMIN;print(v.align,svg.getAttribute('preserveAspectRatio'));${error("v.align=0")}`,
    meetOrSlice: `print(v.meetOrSlice);v.meetOrSlice=SVGPreserveAspectRatio.SVG_MEETORSLICE_SLICE;print(v.meetOrSlice,svg.getAttribute('preserveAspectRatio'));${error("v.meetOrSlice=99")}`
  });
  group("SVGTransform", transform, {
    angle: `print(v.angle);v.setRotate(-70,1,1);print(v.angle);v.setScale(2,3);print(v.angle);`,
    matrix: `const a=v.matrix;v.setTranslate(5,7);print(v.matrix===a,a.e,a.f,v.type);a.a=4;print(v.type,v.matrix.a);`,
    type: `print(v.type);v.setScale(2,3);print(v.type);v.setSkewX(45);print(v.type);v.setRotate(0,0,0);print(v.type);`,
    setMatrix: `const m=svg.createSVGMatrix();m.a=4;m.f=15;v.setMatrix(m);m.a=1;print(v.type,v.matrix.a,v.matrix.f,v.matrix===m);`,
    setRotate: `v.setRotate(90,2,3);const m=v.matrix;print(v.angle,v.type,Math.round(m.a),m.b,m.c,Math.round(m.d),Math.round(m.e),Math.round(m.f));`,
    setScale: `v.setScale(-2,3);print(v.type,v.matrix.a,v.matrix.d,v.matrix.e);`,
    setSkewX: `v.setSkewX(45);print(v.type,v.angle,Math.round(v.matrix.c*1000),v.matrix.b);`,
    setSkewY: `v.setSkewY(-45);print(v.type,v.angle,Math.round(v.matrix.b*1000),v.matrix.c);`,
    setTranslate: `v.setTranslate(3,-8);print(v.type,v.matrix.a,v.matrix.e,v.matrix.f);`
  });
  for (const [type, tag, keys] of [
    ["SVGRectElement", "rect", "x y width height rx ry"],
    ["SVGCircleElement", "circle", "cx cy r"],
    ["SVGLineElement", "line", "x1 x2 y1 y2"],
    ["SVGEllipseElement", "ellipse", "cx cy rx ry"],
    ["SVGLinearGradientElement", "linearGradient", "x1 x2 y1 y2"],
    ["SVGRadialGradientElement", "radialGradient", "cx cy r fx fy fr"],
    ["SVGMarkerElement", "marker", "refX refY markerWidth markerHeight"],
    ["SVGImageElement", "image", "x y width height"],
    ["SVGPatternElement", "pattern", "x y width height"],
    ["SVGMaskElement", "mask", "x y width height"],
    ["SVGForeignObjectElement", "foreignObject", "x y width height"],
    ["SVGUseElement", "use", "x y width height"],
    ["SVGSVGElement", "svg", "x y width height"],
    ["SVGTextPathElement", "textPath", "startOffset"]
  ]) {
    for (const k of keys.split(" ")) {
      run(
        type + "." + k,
        el(tag) +
          `el.setAttribute('${k}','2.5px');const a=el.${k};print(a instanceof SVGAnimatedLength,a.baseVal.value,a.animVal.value);a.baseVal.value=7;print(el.getAttribute('${k}'),a.animVal.value);el.setAttribute('${k}','9');print(el.${k}===a,a.baseVal.value);`
      );
    }
  }
}

function svgLists(browser: Browser) {
  const { group } = browser;
  const el = (tag: string, attr: string, value: string) =>
    root +
    `const el=document.createElementNS(ns,'${tag}');svg.appendChild(el);el.setAttribute('${attr}','${value}');`;
  const lists = [
    [
      "SVGPointList",
      "polygon",
      "points",
      "1,2 3,4",
      "points",
      "const item=svg.createSVGPoint();item.x=7;item.y=8;",
      ".x",
      "a.x=31;"
    ],
    [
      "SVGTransformList",
      "g",
      "transform",
      "translate(1 2) scale(3)",
      "transform.baseVal",
      "const item=svg.createSVGTransform();item.setTranslate(7,8);",
      ".matrix.e",
      "a.setTranslate(31,2);"
    ],
    [
      "SVGLengthList",
      "text",
      "x",
      "1px 3px",
      "x.baseVal",
      "const item=svg.createSVGLength();item.value=7;",
      ".value",
      "a.value=31;"
    ],
    [
      "SVGNumberList",
      "text",
      "rotate",
      "1 3",
      "rotate.baseVal",
      "const item=svg.createSVGNumber();item.value=7;",
      ".value",
      "a.value=31;"
    ],
    [
      "SVGStringList",
      "g",
      "systemLanguage",
      "en, fr",
      "systemLanguage",
      "const item='es';",
      "",
      ""
    ]
  ];
  for (const [type, tag, attr, val, path, item, key, mutate] of lists) {
    const setup = el(tag, attr, val) + `const v=el.${path};`;
    identity(browser, type, setup);
    group(type, setup, {
      "[Symbol.iterator]": `const it=v[Symbol.iterator]();print(it.next().value!${key},it.next().value!${key},it.next().done);`,
      length: `print(v.length);el.setAttribute('${attr}','');print(v.length,el.${path}===v);`,
      numberOfItems: `print(v.numberOfItems);v.removeItem(0);print(v.numberOfItems,v.length);`,
      clear: `v.clear();print(v.numberOfItems,v.length,el.getAttribute('${attr}'),el.hasAttribute('${attr}'));`,
      getItem: `const a=v.getItem(0);print(a${key},a===v[0],a===v.getItem(0),v.getItem(1)${key});${error("v.getItem(2)")}`,
      appendItem: `const a=v.getItem(0);const b=v.appendItem(a);${mutate}print(v.length,a===b,a${key},b${key},v[2]${key},el.getAttribute('${attr}'));`,
      initialize:
        item +
        `const a=v.initialize(item);print(v.length,a===item,a${key},v[0]${key},el.getAttribute('${attr}'));`,
      insertItemBefore:
        item +
        `const a=v.insertItemBefore(item,1);print(v.length,v[0]${key},v[1]${key},v[2]${key},a===item);const b=v.insertItemBefore(item,99);print(v.length,b${key},el.getAttribute('${attr}'));`,
      replaceItem:
        item +
        `const a=v[0];const b=v.replaceItem(item,0);${mutate}print(v.length,b===item,v[0]${key},a${key},el.getAttribute('${attr}'));${error("v.replaceItem(item,9)")}`,
      removeItem: `const a=v[0];const b=v.removeItem(0);${mutate}print(v.length,a===b,a${key},b${key},v[0]${key},el.getAttribute('${attr}'));${error("v.removeItem(9)")}`
    });
  }
  group(
    "SVGTransformList",
    el("g", "transform", "translate(4 6) scale(3 5)") + "const v=el.transform.baseVal;",
    {
      consolidate: `const a=v.consolidate()!;print(v.length,a.type,a.matrix.a,a.matrix.d,a.matrix.e,a.matrix.f);v.clear();print(v.consolidate()===null);`,
      createSVGTransformFromMatrix: `const m=svg.createSVGMatrix();m.e=8;const a=v.createSVGTransformFromMatrix(m);m.e=4;print(a.type,a.matrix.e,v.length);`
    }
  );
  group("SVGAnimatedPoints", el("polygon", "points", "1,2 3,4"), {
    points: `const p=el.points;p[0].x=8;print(p===el.points,p[0].x,el.getAttribute('points'));`,
    animatedPoints: `const a=el.animatedPoints;print(a===el.points,a.length,a[1].x);el.points[1].x=8;print(a[1].x);${error("a.clear()")}`
  });
  group("SVGTests", el("g", "systemLanguage", "en, fr"), {
    systemLanguage: `const a=el.systemLanguage;print(a.length,a[0],a[1]);a.appendItem('de');print(el.getAttribute('systemLanguage'));`,
    requiredExtensions: `el.setAttribute('requiredExtensions','urn:a urn:b');const a=el.requiredExtensions;print(a.length,a[0],a[1]);a.removeItem(0);print(el.getAttribute('requiredExtensions'));`
  });
  for (const [type, tag, attr, val, key, member, update] of [
    [
      "SVGAnimatedLength",
      "rect",
      "width",
      "9px",
      "width",
      ".value",
      "v.baseVal.value=6"
    ],
    [
      "SVGAnimatedAngle",
      "marker",
      "orient",
      "30deg",
      "orientAngle",
      ".value",
      "v.baseVal.value=6"
    ],
    [
      "SVGAnimatedLengthList",
      "text",
      "x",
      "9 5",
      "x",
      "[0].value",
      "v.baseVal[0].value=6"
    ],
    [
      "SVGAnimatedNumberList",
      "text",
      "rotate",
      "9 5",
      "rotate",
      "[0].value",
      "v.baseVal[0].value=6"
    ],
    [
      "SVGAnimatedTransformList",
      "g",
      "transform",
      "translate(9 5)",
      "transform",
      "[0].matrix.e",
      "v.baseVal[0].setTranslate(6,2)"
    ],
    [
      "SVGAnimatedPreserveAspectRatio",
      "svg",
      "preserveAspectRatio",
      "xMinYMin slice",
      "preserveAspectRatio",
      ".align",
      "v.baseVal.align=6"
    ],
    [
      "SVGAnimatedRect",
      "svg",
      "viewBox",
      "9 5 10 20",
      "viewBox",
      ".x",
      "v.baseVal.x=6"
    ],
    ["SVGAnimatedNumber", "path", "pathLength", "9", "pathLength", "", "v.baseVal=6"],
    ["SVGAnimatedString", "g", "class", "blue", "className", "", "v.baseVal='green'"],
    [
      "SVGAnimatedBoolean",
      "feConvolveMatrix",
      "preserveAlpha",
      "false",
      "preserveAlpha",
      "",
      "v.baseVal=true"
    ],
    [
      "SVGAnimatedInteger",
      "feConvolveMatrix",
      "targetX",
      "9",
      "targetX",
      "",
      "v.baseVal=6"
    ],
    [
      "SVGAnimatedEnumeration",
      "linearGradient",
      "spreadMethod",
      "pad",
      "spreadMethod",
      "",
      "v.baseVal=2"
    ]
  ]) {
    const setup = el(tag, attr, val) + `const v=el.${key};`;
    identity(browser, type, setup);
    const mutation =
      type === "SVGAnimatedRect"
        ? "print(Reflect.set(v.animVal,'x',22))"
        : member
          ? update.replace("baseVal", "animVal")
          : "v.animVal";
    group(type, setup, {
      baseVal: `print(v.baseVal${member});${update};print(v.baseVal${member},v.animVal${member},el.getAttribute('${attr}'));`,
      animVal:
        `print(v.animVal${member},v.animVal===v.baseVal);${update};print(v.animVal${member});` +
        (member ? error(mutation) : `print(Reflect.set(v,'animVal',v.baseVal));`)
    });
  }
  group("SVGFitToViewBox", root, {
    viewBox: `svg.setAttribute('viewBox','1 2 30 40');const v=svg.viewBox.baseVal;print(v.x,v.y,v.width,v.height);v.width=20;print(svg.getAttribute('viewBox'));`,
    preserveAspectRatio: `svg.setAttribute('preserveAspectRatio','xMaxYMax slice');const v=svg.preserveAspectRatio.baseVal;print(v.align,v.meetOrSlice);v.align=2;print(svg.getAttribute('preserveAspectRatio'));`
  });
}

// Read the underlying attribute after a property assignment, then mutate it
// directly so an ordinary expando property cannot satisfy the comparison.
function svgAttributes({ run }: Browser) {
  for (const [tag, type, key, value] of [
    ["a", "SVGAElement", "download", "file"],
    ["a", "SVGAElement", "hreflang", "de"],
    ["a", "SVGAElement", "ping", "/one /two"],
    ["a", "SVGAElement", "referrerPolicy", "no-referrer"],
    ["a", "SVGAElement", "rel", "noopener"],
    ["a", "SVGAElement", "type", "text/plain"],
    ["script", "SVGScriptElement", "type", "application/json"],
    ["style", "SVGStyleElement", "type", "text/css"],
    ["style", "SVGStyleElement", "media", "screen"],
    ["style", "SVGStyleElement", "title", "style-name"]
  ]) {
    const attr = key.toLowerCase();
    run(
      `${type}.${key}`,
      root +
        `const el=document.createElementNS(ns,'${tag}');svg.appendChild(el);
      print(el.${key}==='');el.${key}='${value}';print(el.getAttribute('${attr}'));
      el.removeAttribute('${attr}');print(el.${key}==='');
      el.setAttribute('${attr}','${value}');print(el.${key});`
    );
  }
}
