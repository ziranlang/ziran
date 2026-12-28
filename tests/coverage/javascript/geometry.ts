import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function geometry(p: Probes) {
  const { run: probe, group } = browserProbes(p);
  // An ID ending in .d would give the emitter a declaration file (.d.ts).
  // Keep the inventory key unchanged when naming the runnable program.
  function run(name: string, body: string) {
    probe(name, body);
    if (name.endsWith(".d")) {
      p.programs[p.programs.length - 1].id += "-value";
    }
  }

  const coords = "x y z w".split(" "),
    points = "p1 p2 p3 p4".split(" ");
  const aliases = { a: "m11", b: "m12", c: "m21", d: "m22", e: "m41", f: "m42" };
  const both: Record<string, string> = {
    ...aliases,
    ...Object.fromEntries(Object.entries(aliases).map(([x, y]) => [y, x]))
  };
  const fields =
    "m11 m12 m13 m14 m21 m22 m23 m24 m31 m32 m33 m34 m41 m42 m43 m44".split(" ");
  const all = "[1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16]",
    affine = "[2,0,0,4,6,8]";
  const invalid = (expr: string) =>
    `try{${expr};print('accepted')}catch(e){print(e instanceof TypeError)}`;
  for (const [alias, type] of Object.entries({
    SVGPoint: "DOMPoint",
    SVGMatrix: "DOMMatrix",
    SVGRect: "DOMRect",
    WebKitCSSMatrix: "DOMMatrix"
  })) {
    const actual = alias.startsWith("SVG")
      ? `const el=document.createElementNS('http://www.w3.org/2000/svg','svg');const v=el.create${alias}();print(v instanceof ${alias},v instanceof ${type},Object.getPrototypeOf(v)===${alias}.prototype);`
      : "";
    run(
      alias,
      `print(typeof ${alias},${alias}===${type},${alias}.prototype===${type}.prototype);${actual}try{const a=new ${alias}();print(a instanceof ${type})}catch(e){print(e instanceof TypeError,'illegal')}`
    );
  }
  for (const base of ["DOMPoint", "DOMMatrix", "DOMQuad"]) {
    for (const name of base === "DOMQuad" ? [base] : [base, base + "ReadOnly"]) {
      const parent = base === name && name !== "DOMQuad" ? name + "ReadOnly" : "Object";
      run(
        name + ".prototype",
        `const p=${name}.prototype;print(Object.getPrototypeOf(new ${name}())===p,p.constructor===${name},Object.getPrototypeOf(p)===${parent}.prototype);`
      );
    }
  }
  for (const type of ["DOMPoint", "DOMPointReadOnly"]) {
    run(
      type,
      `const p=new ${type}();print(p.x,p.y,p.z,p.w,p instanceof DOMPointReadOnly,p instanceof DOMPoint);const q=new ${type}(-0,Infinity,NaN,0);print(Object.is(q.x,-0),q.y,Number.isNaN(q.z),q.w);`
    );
    run(
      type + ".fromPoint",
      `const a=new DOMPoint(-2,3,4,5);const p=${type}.fromPoint(a);a.x=0;print(p.x,p.y,p.z,p.w,p instanceof ${type},p===a,${type}.fromPoint({z:2}).w);`
    );
    for (const key of coords) {
      run(
        type + "." + key,
        `const p=new ${type}(2,3,4,5);print(p.${key},Reflect.set(p,'${key}',-4.5),p.${key});`
      );
    }
  }
  for (const key of coords) {
    run(
      "DOMPointInit." + key,
      `const p=DOMPoint.fromPoint({${key}:-2.5});print(p.x,p.y,p.z,p.w);`
    );
  }
  group("DOMPointReadOnly", "const p=new DOMPointReadOnly(1,2,3,4);", {
    matrixTransform: `const r=p.matrixTransform({a:2,d:3,m33:4,e:5,f:6,m43:7,m14:8});print(r instanceof DOMPoint,r.x,r.y,r.z,r.w,p.x,p.w);`,
    toJSON: `const a=p.toJSON();print(a.x,a.y,a.z,a.w);a.x=0;print(p.x,p.toJSON()===a);`
  });
  for (const type of ["DOMMatrix", "DOMMatrixReadOnly"]) {
    run(
      type,
      `const m=new ${type}();const a=new ${type}(${affine});print(m.isIdentity,m.is2D,a.a,a.d,a.e,a.f,a.is2D,a instanceof DOMMatrixReadOnly,a instanceof DOMMatrix);${invalid("new " + type + "([1,2,3])")}`
    );
    run(
      type + ".fromMatrix",
      `const m=${type}.fromMatrix({a:2,m11:2,f:6,m43:9});print(m instanceof ${type},m.a,m.m42,m.m43,m.is2D);${invalid(type + ".fromMatrix({b:3,m12:4})")}`
    );
    for (const suffix of ["Float32Array", "Float64Array"]) {
      run(
        type + ".from" + suffix,
        `const a=new ${suffix}(${affine});const m=${type}.from${suffix}(a);a[0]=7;print(m instanceof ${type},m.a,m.d,m.e,m.f,m.is2D);${invalid(type + ".from" + suffix + "(new " + suffix + "(5))")}`
      );
    }
    for (const key of [...Object.keys(aliases), ...fields]) {
      const alt = both[key] ?? key;
      run(
        type + "." + key,
        `const m=new ${type}(${all});print(m.${key},m.${alt},Reflect.set(m,'${key}',-6.5),m.${key},m.${alt});`
      );
    }
  }
  for (const [key, other] of Object.entries(both)) {
    run(
      "DOMMatrix2DInit." + key,
      `const m=DOMMatrix.fromMatrix({${key}:2.5});print(m.${key},m.${other},m.is2D);${invalid("DOMMatrix.fromMatrix({" + key + ":2," + other + ":3})")}`
    );
  }
  for (const key of fields.filter((k) => !(k in both))) {
    run(
      "DOMMatrixInit." + key,
      `const m=DOMMatrix.fromMatrix({${key}:3});print(m.${key},m.is2D,m.isIdentity);${invalid("DOMMatrix.fromMatrix({" + key + ":3,is2D:true})")}`
    );
  }
  run(
    "DOMMatrixInit.is2D",
    `const m=DOMMatrix.fromMatrix({is2D:false});print(m.is2D,m.isIdentity);${invalid("DOMMatrix.fromMatrix({is2D:true,m13:1})")}`
  );
  const matrix = `const m=new DOMMatrixReadOnly(${affine});`;
  group("DOMMatrixReadOnly", matrix, {
    is2D: `const a=new DOMMatrix();print(m.is2D,a.is2D);a.m13=3;print(a.is2D);a.m13=0;print(a.is2D,a.isIdentity);`,
    isIdentity: `const a=new DOMMatrix();print(m.isIdentity,a.isIdentity);a.f=8;print(a.isIdentity);a.f=0;print(a.isIdentity);`,
    toJSON: `const r=m.toJSON();print(r.is2D,r.isIdentity,r.a,r.m11,r.d,r.m22,r.e,r.m41,r.f,r.m42,r.m33,r.m44);r.a=4;print(m.a,m.toJSON()===r);`,
    toString: `print(m.toString(),new DOMMatrixReadOnly('translate(3px, 5px) scale(2)').toString());try{new DOMMatrixReadOnly([NaN,0,0,1,2,3]).toString()}catch(e){if(e instanceof DOMException)print(e.name)}`,
    transformPoint: `const p=m.transformPoint({x:2,y:-3,z:4,w:2});print(p instanceof DOMPoint,p.x,p.y,p.z,p.w,m.transformPoint().x);`
  });
  for (const suffix of ["Float32Array", "Float64Array"]) {
    run(
      "DOMMatrixReadOnly.to" + suffix,
      `const m=new DOMMatrixReadOnly(${all});const a=m.to${suffix}();print(a instanceof ${suffix},a.length,a.join(','));a[12]=0;print(m.m41);`
    );
  }
  const operations = {
    multiply: "{a:3,d:5,e:7,f:11}",
    rotate: "90",
    rotateAxisAngle: "1,0,0,90",
    rotateFromVector: "0,2",
    scale: "2,3,4,1,2,3",
    scale3d: "2,1,2,3",
    skewX: "45",
    skewY: "45",
    translate: "3,4,5"
  };
  for (const [type, methods] of [
    [
      "DOMMatrixReadOnly",
      { ...operations, flipX: "", flipY: "", inverse: "", scaleNonUniform: "3,5" }
    ],
    [
      "DOMMatrix",
      {
        ...operations,
        preMultiply: operations.multiply,
        invert: "",
        setMatrixValue: "'translate(4px, 7px) scale(2)'"
      }
    ]
  ] as const) {
    for (const [key, args] of Object.entries(methods)) {
      const method =
        key + (type === "DOMMatrix" && key !== "setMatrixValue" ? "Self" : "");
      const singular =
        key === "invert" || key === "inverse"
          ? `const z=new ${type}([0,0,0,0,0,0]).${method}();print(z.is2D,Number.isNaN(z.a),Number.isNaN(z.m44));`
          : "";
      run(
        type + "." + method,
        `const m=new ${type}(${affine});const a=m.${method}(${args});print(a===m,a instanceof DOMMatrix,a.is2D,m.e,m.f);print(${fields.map((f) => `Math.round(a.${f}*1000)`).join(",")});${singular}`
      );
    }
  }
  const quad = `const q=new DOMQuad({x:1,y:2},{x:3,y:-4},{x:5,y:6},{x:-7,y:8});`;
  run(
    "DOMQuad",
    `const q=new DOMQuad();print(q.p1 instanceof DOMPoint,q.p1===q.p2,q.p1.x,q.p2.y,q.p3.z,q.p4.w);`
  );
  group("DOMQuad", quad, {
    fromQuad: `const a=DOMQuad.fromQuad(q);q.p1.x=10;print(a.p1===q.p1,a.p1.x,a.p2.y,a.p3.x,a.p4.y);`,
    fromRect: `const a=DOMQuad.fromRect({x:4,y:5,width:-8,height:-3});print(a.p1.x,a.p1.y,a.p2.x,a.p2.y,a.p3.x,a.p3.y,a.p4.x,a.p4.y);`,
    getBounds: `const r=q.getBounds();print(r instanceof DOMRect,r.x,r.y,r.width,r.height);q.p3.x=30;print(r.width,q.getBounds().width);`,
    toJSON: `const r=q.toJSON();print(r.p1.x,r.p2.y,r.p3.x,r.p4.y,r.p1===q.p1,r.p1 instanceof DOMPoint);`
  });
  for (const k of points) {
    run(
      "DOMQuad." + k,
      quad +
        `const a=q.${k};print(a===q.${k},a.x,a.y,Reflect.set(q,'${k}',new DOMPoint()));a.x=22;print(q.${k}.x,q.getBounds().right);`
    );
    run(
      "DOMQuadInit." + k,
      `const q=DOMQuad.fromQuad({${k}:{x:8,w:2}});print(q.p1.x,q.p2.x,q.p3.x,q.p4.x,q.${k}.w);`
    );
  }
}
