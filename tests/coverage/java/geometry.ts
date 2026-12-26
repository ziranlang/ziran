import fs from "node:fs";
import type { Case } from "./cases.ts";

export const geometry: Case[] = [];
const inventory = new Set<string>(
  JSON.parse(
    fs.readFileSync(new URL("./inventory.json", import.meta.url), "utf8")
  ).features.map((x: { name: string }) => x.name)
);
const pkg = "java.awt.geom.";
const point = pkg + "Point2D",
  rect = pkg + "Rectangle2D";
const shapeFields = ["x", "y", "width", "height"];
const layouts: Record<string, [string, string[]]> = {
  Point2D: ["setLocation", ["x", "y"]],
  Line2D: ["setLine", ["x1", "y1", "x2", "y2"]],
  Rectangle2D: ["setRect", shapeFields],
  Ellipse2D: ["setFrame", shapeFields],
  RoundRectangle2D: ["setRoundRect", [...shapeFields, "arcwidth", "archeight"]],
  Arc2D: ["setArc", [...shapeFields, "start", "extent"]],
  QuadCurve2D: ["setCurve", ["x1", "y1", "ctrlx", "ctrly", "x2", "y2"]],
  CubicCurve2D: [
    "setCurve",
    ["x1", "y1", "ctrlx1", "ctrly1", "ctrlx2", "ctrly2", "x2", "y2"]
  ]
};
const names: Record<string, string> = {
  arcwidth: "ArcWidth",
  archeight: "ArcHeight",
  start: "AngleStart",
  extent: "AngleExtent",
  ctrlx: "CtrlX",
  ctrly: "CtrlY",
  ctrlx1: "CtrlX1",
  ctrly1: "CtrlY1",
  ctrlx2: "CtrlX2",
  ctrly2: "CtrlY2"
};
const inspect = (value: string, fields: string[]) =>
  fields.map((f) => `(int)${value}.${f}`).join('+"/"+');
const pt = (x: number, y: number) => `new ${point}.Double(${x},${y})`;
const box = `new ${rect}.Double(4,6,9,12)`;
for (const [base, [setter, fields]] of Object.entries(layouts)) {
  for (const type of ["Float", "Double"]) {
    const owner = pkg + base + "." + type;
    const arc = base === "Arc2D";
    const numbers = [-2, 3, 11, 17, 29, 37, 43, 53].slice(0, fields.length);
    const args = (offset: number, kind = type.toLowerCase()) =>
      numbers.map((n) => `${n + offset}.${kind === "float" ? "5f" : "5d"}`).join(",") +
      (arc ? ",2" : "");
    const params = (kind: string) =>
      fields.map(() => kind).join(",") + (arc ? ",int" : "");
    const init = `var a=new ${owner}(${args(0)});`;
    const observed = inspect("a", fields) + (arc ? '+"/"+a.getArcType()' : "");
    function check(signature: string, expression: string, setup = init) {
      const api = owner + "." + signature;
      if (inventory.has(api)) {
        geometry.push({
          id: "geometry-" + api,
          api,
          batch: true,
          section: "",
          setup,
          expression
        });
      }
    }
    check(`${type}()`, observed, `var a=new ${owner}();`);
    check(`${type}(${params(type.toLowerCase())})`, observed);
    for (const k of type === "Float" ? ["float", "double"] : ["double"]) {
      check(`${setter}(${params(k)})`, observed, init + `a.${setter}(${args(5, k)});`);
    }
    for (const f of fields) {
      const suffix = names[f] ?? f[0].toUpperCase() + f.slice(1);
      check(f, `(int)(a.${f}*4)`);
      check(`get${suffix}()`, `(int)(a.get${suffix}()*4)`);
    }
    for (const fn of ["getP1", "getP2", "getCtrlPt", "getCtrlP1", "getCtrlP2"]) {
      check(fn + "()", '(int)p.getX()+"/"+(int)p.getY()', init + `var p=a.${fn}();`);
    }
    check("isEmpty()", 'a.isEmpty()+"/"+b.isEmpty()', init + `var b=new ${owner}();`);
    check(
      "getBounds2D()",
      inspect("p", ["getX()", "getY()", "getWidth()", "getHeight()"]),
      init + "var p=a.getBounds2D();"
    );
    if (base === "Line2D") {
      check(
        `${type}(${point},${point})`,
        observed,
        `var a=new ${owner}(${pt(2, 3)},${pt(-4, 9)});`
      );
    }
    if (base === "Rectangle2D") {
      check(`setRect(${rect})`, observed, init + `a.setRect(${box});`);
      for (const method of ["createIntersection", "createUnion"]) {
        check(
          `${method}(${rect})`,
          inspect("p", ["getX()", "getY()", "getWidth()", "getHeight()"]),
          init + `var p=a.${method}(${box});`
        );
      }
      check(
        "outcode(double,double)",
        'a.outcode(-3,22)+"/"+a.outcode(1,5)+"/"+a.outcode(27,-4)'
      );
    }
    if (base === "RoundRectangle2D") {
      check(
        `setRoundRect(${pkg}RoundRectangle2D)`,
        observed,
        init + `a.setRoundRect(new ${owner}(${args(3)}));`
      );
    }
    if (arc) {
      check(`${type}(int)`, observed, `var a=new ${owner}(1);`);
      check(
        `${type}(${rect},double,double,int)`,
        observed,
        `var a=new ${owner}(${box},27,-56,1);`
      );
      for (const field of ["Start", "Extent"]) {
        check(
          `setAngle${field}(double)`,
          observed,
          init + `a.setAngle${field}(-87.25);`
        );
      }
    }
  }
}
