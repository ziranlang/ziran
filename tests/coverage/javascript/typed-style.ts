import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = ReturnType<typeof browserProbes>;

export function typedStyle(p: Probes) {
  const browser = browserProbes(p);
  arithmetic(browser);
  mathValues(browser);
  styleValues(browser);
  transforms(browser);
  propertyMaps(browser);
}

const invalid = (action: string) =>
  `try{${action};print('accepted')}catch(e){if(e instanceof DOMException)print(e.name);else print(e instanceof TypeError)}`;

function instance(
  { run }: Browser,
  type: string,
  expr: string,
  parent: string,
  rejected?: string
) {
  run(
    type,
    `const a=${expr};print(a instanceof ${type},a instanceof ${parent},Object.prototype.toString.call(a));${rejected ? invalid(rejected) : ""}`
  );
  run(
    type + ".prototype",
    `const p=${type}.prototype;print(p.constructor===${type},Object.getPrototypeOf(p)===${parent}.prototype,p.isPrototypeOf(${expr}));`
  );
}

function arithmetic({ group, run }: Browser) {
  group("CSSNumericValue", `const a=CSS.px(6);`, {
    add: `print(String(a.add(CSS.px(3),CSS.px(-1))),String(a.add(CSS.em(2))),String(a));${invalid("a.add(CSS.ms(1))")}`,
    sub: `print(String(a.sub(CSS.px(1),CSS.px(2))),String(a.sub(CSS.em(2))),String(a));${invalid("a.sub(1)")}`,
    mul: `print(String(a.mul(2,3)),String(a.mul(CSS.s(2))),String(a));`,
    div: `print(String(a.div(2,3)),String(a.div(CSS.s(2))),String(a));try{a.div(0)}catch(e){print(e instanceof RangeError)}print(String(a.div(CSS.px(0))));`,
    min: `print(String(a.min(CSS.px(2),CSS.px(8))),String(a.min(CSS.em(3))),String(a));${invalid("a.min(CSS.s(2))")}`,
    max: `print(String(a.max(CSS.px(2),CSS.px(8))),String(a.max(CSS.em(3))),String(a));${invalid("a.max(2)")}`,
    equals: `print(a.equals(),a.equals(CSS.px(6)),a.equals(CSS.px(6),CSS.px(7)),a.equals(6),CSS.number(6).equals(6),CSS.s(1).equals(CSS.ms(1000)));`,
    to: `print(String(a.to('pt')),String(CSS.s(1.25).to('ms')),String(CSS.turn(0.5).to('DEG')),String(a));${invalid("a.to('s')")}${invalid("CSS.em(1).to('px')")}`,
    toSum: `const s=a.add(CSS.cm(2.54),CSS.em(1)).toSum('em','px');print(s instanceof CSSMathSum,s.values.length,String(s));${invalid("a.toSum('deg')")}`,
    type: `print(JSON.stringify(a.type()),JSON.stringify(a.div(CSS.s(2)).type()),JSON.stringify(a.div(CSS.px(3)).type()));`,
    parse: `for(const t of ['1.25e2px','-0.5turn','calc(2px + 3em)','min(1s, 20ms)']){const v=CSSNumericValue.parse(t);print(v.constructor.name,String(v))}${invalid("CSSNumericValue.parse('2garbage')")}`
  });
  for (const [key, unit] of Object.entries({
    angle: "deg",
    flex: "fr",
    frequency: "Hz",
    length: "em",
    percent: "percent",
    resolution: "dpi",
    time: "ms"
  })) {
    run(
      "CSSNumericType." + key,
      `const a=CSS.${unit}(3);print(a.type().${key},a.mul(a).type().${key},CSS.number(1).div(a).type().${key},CSS.number(1).type().${key});`
    );
  }
  run(
    "CSSNumericType.percentHint",
    `const a=CSS.percent(10);print(a.type().percentHint,a.add(CSS.px(1)).type().percentHint,a.add(CSS.deg(2)).type().percentHint);`
  );
}

// The list iterators must expose the original objects in order, including
// the identity of the list supplied as the callback's third argument.
function list({ group }: Browser, type: string, expr: string) {
  group(type, `const a=${expr};`, {
    length: `print(a.length,String(a[0]),String(a[a.length-1]),a[a.length],Reflect.set(a,'length',0),a.length);`,
    "[Symbol.iterator]": `const i=a[Symbol.iterator]();print(i.next().value===a[0],i[Symbol.iterator]()===i,[...i].map(String).join('|'),i.next().done);`,
    entries: `for(const [k,x] of a.entries())print(k,x===a[k],String(x));`,
    keys: `print([...a.keys()].join(','));`,
    values: `const v=[...a.values()];print(v.length,v[0]===a[0],v.map(String).join('|'));`,
    forEach: `const tag={};a.forEach(function(this:object,v,k,o){print(this===tag,o===a,k,v===a[k],String(v))},tag);`
  });
}

function mathValues(browser: Browser) {
  const { run } = browser;
  const sum = "new CSSMathSum(CSS.px(2),CSS.em(3))";
  instance(browser, "CSSMathValue", sum, "CSSNumericValue", "new CSSMathValue()");
  run(
    "CSSMathValue.operator",
    `for(const a of [${sum},new CSSMathProduct(2,3),new CSSMathNegate(1),new CSSMathInvert(2),new CSSMathMax(1,3),new CSSMathMin(2,3),new CSSMathClamp(1,2,3)])print(a.operator,Reflect.set(a,'operator','other'),a.operator);`
  );
  for (const op of ["Sum", "Product", "Min", "Max"]) {
    const type = "CSSMath" + op;
    const other = op === "Product" ? "2" : "CSS.em(3)";
    instance(
      browser,
      type,
      `new ${type}(CSS.px(4),${other})`,
      "CSSMathValue",
      `new ${type}()`
    );
    run(
      type + ".values",
      `const x=CSS.px(4);const a=new ${type}(x,${other});const b=a.values;print(b===a.values,b.length,b[0]===x,String(b[1]),String(a));x.value=5;print(String(a),Reflect.set(b,'0',CSS.px(9)),String(b[0]));`
    );
  }
  for (const op of ["Negate", "Invert"]) {
    const type = "CSSMath" + op;
    instance(browser, type, `new ${type}(CSS.s(2))`, "CSSMathValue");
    run(
      type + ".value",
      `const x=CSS.px(2);const a=new ${type}(x);print(a.value===x,String(a),Reflect.set(a,'value',3));x.value=5;print(String(a.value),String(new ${type}(3).value));`
    );
  }
  instance(
    browser,
    "CSSMathClamp",
    "new CSSMathClamp(1,2,3)",
    "CSSMathValue",
    "new CSSMathClamp(1,CSS.ms(2),3)"
  );
  for (const [i, k] of ["lower", "value", "upper"].entries()) {
    run(
      "CSSMathClamp." + k,
      `const x=[CSS.px(1),CSS.px(2),CSS.px(3)];const a=new CSSMathClamp(x[0],x[1],x[2]);print(a.${k}===x[${i}],String(a.${k}),Reflect.set(a,'${k}',4));x[${i}].value=5;print(String(a));`
    );
  }
  const arr = sum + ".values";
  instance(browser, "CSSNumericArray", arr, "Object", "new CSSNumericArray()");
  list(browser, "CSSNumericArray", arr);
}

function styleValues(browser: Browser) {
  const { run } = browser;
  run(
    "CSSStyleValue.parse",
    `for(const [prop,s] of [['width','5px'],['display','block'],['--x','a var(--z)'],['transform','scale(2)']]){const a=CSSStyleValue.parse(prop,s);print(a.constructor.name,String(a))}${invalid("CSSStyleValue.parse('width','5s')")}`
  );
  run(
    "CSSStyleValue.parseAll",
    `const a=CSSStyleValue.parseAll('animation-duration','1s, 500ms');print(a.length,a.map(String).join('|'));${invalid("CSSStyleValue.parseAll('not-a-property','red')")}`
  );
  instance(
    browser,
    "CSSImageValue",
    `CSSStyleValue.parse('background-image','url("data:,example")')`,
    "CSSStyleValue",
    "new CSSImageValue()"
  );
  instance(
    browser,
    "CSSKeywordValue",
    `new CSSKeywordValue('auto')`,
    "CSSStyleValue",
    `new CSSKeywordValue('')`
  );
  run(
    "CSSKeywordValue.value",
    `const a=new CSSKeywordValue('Auto');print(a.value,String(a));a.value='a b';print(a.value,String(a));${invalid("a.value=''")}print(a.value);`
  );
  const variable = `new CSSVariableReferenceValue('--fg')`;
  instance(
    browser,
    "CSSVariableReferenceValue",
    variable,
    "Object",
    `new CSSVariableReferenceValue('fg')`
  );
  run(
    "CSSVariableReferenceValue.variable",
    `const v=${variable};print(v.variable);v.variable='--bg';${invalid("v.variable='red'")}print(v.variable,String(new CSSUnparsedValue([v])));`
  );
  run(
    "CSSVariableReferenceValue.fallback",
    `const b=new CSSUnparsedValue(['blue']);const v=new CSSVariableReferenceValue('--fg',b);print(v.fallback===b,${variable}.fallback,Reflect.set(v,'fallback',null));b[0]='red';print(String(new CSSUnparsedValue([v])));`
  );
  const input = `new CSSUnparsedValue(['a ',${variable},' b'])`;
  instance(browser, "CSSUnparsedValue", input, "CSSStyleValue");
  list(browser, "CSSUnparsedValue", input);
}

function transforms(browser: Browser) {
  const { run, group } = browser;
  const scale = "new CSSScale(2,3)",
    translate = "new CSSTranslate(CSS.px(4),CSS.px(5))";
  instance(
    browser,
    "CSSTransformComponent",
    scale,
    "Object",
    "new CSSTransformComponent()"
  );
  group("CSSTransformComponent", `const a=${translate};`, {
    is2D: `print(a.is2D,String(a));a.is2D=false;print(a.is2D,String(a));`,
    toMatrix: `const m=a.toMatrix();print(m instanceof DOMMatrix,m.e,m.f,m.is2D,a.toMatrix()===m);${invalid("new CSSTranslate(CSS.percent(20),CSS.px(0)).toMatrix()")}`,
    toString: `print(a.toString(),CSSTransformComponent.prototype.toString.call(${scale}));`
  });
  const exprs: Record<string, string> = {
    CSSPerspective: "new CSSPerspective(CSS.px(30))",
    CSSRotate: "new CSSRotate(1,2,3,CSS.deg(45))",
    CSSScale: scale,
    CSSSkew: "new CSSSkew(CSS.deg(15),CSS.deg(30))",
    CSSSkewX: "new CSSSkewX(CSS.deg(30))",
    CSSSkewY: "new CSSSkewY(CSS.deg(15))",
    CSSTranslate: translate,
    CSSMatrixComponent: "new CSSMatrixComponent(new DOMMatrix([1,0,0,2,4,5]))"
  };
  for (const [type, expr] of Object.entries(exprs)) {
    instance(browser, type, expr, "CSSTransformComponent");
  }
  const attributes: Record<string, string[]> = {
    CSSPerspective: ["length"],
    CSSRotate: ["x", "y", "z", "angle"],
    CSSScale: ["x", "y", "z"],
    CSSTranslate: ["x", "y", "z"],
    CSSSkew: ["ax", "ay"],
    CSSSkewX: ["ax"],
    CSSSkewY: ["ay"]
  };
  for (const [type, keys] of Object.entries(attributes)) {
    for (const k of keys) {
      const unit =
        type === "CSSTranslate" || type === "CSSPerspective"
          ? "px"
          : k.startsWith("a")
            ? "deg"
            : "number";
      run(
        type + "." + k,
        `const a=${exprs[type]};print(String(a.${k}),a.is2D);const b=CSS.${unit}(7);a.${k}=b;print(String(a.${k}),String(a),a.is2D);${invalid(`a.${k}=CSS.s(2)`)}print(String(a.${k}));`
      );
    }
  }
  run(
    "CSSMatrixComponent.matrix",
    `const m=new DOMMatrix([1,0,0,1,8,9]);const a=new CSSMatrixComponent(m);print(a.matrix===m,a.matrix===a.matrix,a.matrix.e);m.e=7;print(a.matrix.e);a.matrix=new DOMMatrix();print(a.matrix.e,a.is2D);`
  );
  run(
    "CSSMatrixComponentOptions.is2D",
    `const m=new DOMMatrix();m.m43=2;for(const is2D of [false,true]){const a=new CSSMatrixComponent(m,{is2D});print(a.is2D,a.matrix.m43,a.toMatrix().m43,String(a))}`
  );
  const listExpr = `new CSSTransformValue([${translate},${scale}])`;
  instance(
    browser,
    "CSSTransformValue",
    listExpr,
    "CSSStyleValue",
    "new CSSTransformValue([])"
  );
  list(browser, "CSSTransformValue", listExpr);
  group("CSSTransformValue", `const a=${listExpr};`, {
    is2D: `print(a.is2D);a[0]=new CSSScale(2,3,4);print(a.is2D,String(a));`,
    toMatrix: `const m=a.toMatrix();print(m instanceof DOMMatrix,m.a,m.d,m.e,m.f);a[1]=new CSSScale(4,5);print(m.a,a.toMatrix().a);`
  });
}

function propertyMaps(browser: Browser) {
  const { run, group } = browser;
  const el = `const el=document.createElement('div');el.style.cssText='width:4px;opacity:0.5;animation-duration:1s,2s';`;
  const setup = el + `const a=el.attributeStyleMap;`;
  run(
    "ElementCSSInlineStyle.attributeStyleMap",
    el +
      `const styled:ElementCSSInlineStyle=el;const a=styled.attributeStyleMap;` +
      `print(a===el.attributeStyleMap,String(a.get('width')));el.style.width='8px';print(String(a.get('width')));`
  );
  run(
    "Element.computedStyleMap",
    el +
      `document.body.appendChild(el);const a=el.computedStyleMap();print(a===el.computedStyleMap(),String(a.get('width')));el.style.width='8px';print(String(a.get('width')));`
  );
  instance(
    browser,
    "StylePropertyMap",
    `document.createElement('div').attributeStyleMap`,
    "StylePropertyMapReadOnly",
    "new StylePropertyMap()"
  );
  instance(
    browser,
    "StylePropertyMapReadOnly",
    `document.documentElement.computedStyleMap()`,
    "Object",
    "new StylePropertyMapReadOnly()"
  );
  group("StylePropertyMap", setup, {
    set: `a.set('width',CSS.px(8));print(el.style.width);${invalid("a.set('width',CSS.s(1))")}print(el.style.width);`,
    append: `a.append('animation-duration',CSS.ms(50));print(el.style.animationDuration);${invalid("a.append('width',CSS.px(2))")}print(el.style.width);`,
    delete: `a.delete('width');print(a.has('width'),el.style.width,a.size);a.delete('width');print(a.size);`,
    clear: `a.clear();print(a.size,a.has('width'),el.style.cssText);`
  });
  group("StylePropertyMapReadOnly", setup, {
    size: `print(a.size);el.style.height='3px';print(a.size);el.style.removeProperty('opacity');print(a.size);`,
    get: `print(String(a.get('WIDTH')),String(a.get('animation-duration')),a.get('height'));${invalid("a.get('not-a-property')")}`,
    getAll: `const values=a.getAll('animation-duration');print(values.length,values.map(String).join('|'),a.getAll('height').length);el.style.animationDuration='4s';print(values.length,a.getAll('animation-duration').length);`,
    has: `print(a.has('width'),a.has('height'),a.has('OPACITY'));${invalid("a.has('not-a-property')")}`,
    "[Symbol.iterator]": `for(const [k,v] of a)print(k,Array.from(v,String).join('|'));`,
    entries: `const i=a.entries();print(i[Symbol.iterator]()===i);for(const [k,v] of i)print(k,Array.from(v,String).join('|'));print(i.next().done);`,
    keys: `print([...a.keys()].join('|'));`,
    values: `for(const v of a.values())print(Array.from(v,String).join('|'));`,
    forEach: `const tag={};a.forEach(function(this:object,v,k,o){print(this===tag,a===o,k,v.map(String).join('|'))},tag);`
  });
  run(
    "StylePropertyMapReadOnlyIterator.[Symbol.iterator]",
    setup +
      `const i=a.keys();const j=i[Symbol.iterator]();print(i===j,i.next().value,j.next().value,[...i].join('|'),j.next().done);`
  );
}
