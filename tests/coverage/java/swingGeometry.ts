import type { Case } from "./cases.ts";

export const swingGeometry: Case[] = [];

function family(owner: string, setup = "") {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingGeometry.push({
      api,
      id: "swingGeometry-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  aw = "java.awt.";
const box = sw + "Box",
  layout = sw + "BoxLayout",
  overlay = sw + "OverlayLayout",
  sr = sw + "SizeRequirements",
  spring = sw + "Spring",
  dim = aw + "Dimension",
  container = aw + "Container",
  component = aw + "Component";
const b = family(box);
b(
  "Box(int)",
  "a.getPreferredSize().height",
  `var a=new ${box}(1);a.add(${box}.createVerticalStrut(12));`
);
for (const dir of ["Horizontal", "Vertical"]) {
  const axis = dir === "Horizontal" ? "width" : "height";
  b(
    `create${dir}Box()`,
    `a.getPreferredSize().${axis}`,
    `var a=${box}.create${dir}Box();a.add(${box}.create${dir}Strut(7));a.add(${box}.create${dir}Strut(9));`
  );
  b(`create${dir}Strut(int)`, `${box}.create${dir}Strut(23).getMinimumSize().${axis}`);
  b(`create${dir}Glue()`, `${box}.create${dir}Glue().getMaximumSize().${axis}`);
}
b("createGlue()", `${box}.createGlue().getMaximumSize().height`);
b(
  `createRigidArea(${dim})`,
  `${box}.createRigidArea(new ${dim}(17,25)).getMaximumSize().width`
);
const fill = family(
  box + ".Filler",
  `var d=new ${dim}(5,7);var m=new ${dim}(10,11);var a=new ${box}.Filler(d,d,m);`
);
fill(`Filler(${dim},${dim},${dim})`, "a.getMaximumSize().height");
fill(
  `changeShape(${dim},${dim},${dim})`,
  "a.getPreferredSize().width",
  "a.changeShape(d,m,m);"
);
for (const owner of [layout, overlay]) {
  const init = `var p=new javax.swing.JPanel();var m=new ${owner}(p${owner === layout ? ",0" : ""});p.setLayout(m);var a=${box}.createRigidArea(new ${dim}(15,10));var b=${box}.createRigidArea(new ${dim}(25,20));p.add(a);p.add(b);`;
  const f = family(owner, init);
  if (owner === layout) {
    f(`BoxLayout(${container},int)`, "m.getTarget()==p");
    f("getAxis()", "m.getAxis()");
  } else {
    f(`OverlayLayout(${container})`, "m.getTarget()==p");
  }
  f("getTarget()", "m.getTarget()==b.getParent()");
  for (const k of ["preferred", "minimum", "maximum"]) {
    f(`${k}LayoutSize(${container})`, `m.${k}LayoutSize(p).width`);
  }
  for (const axis of ["X", "Y"]) {
    f(
      `getLayoutAlignment${axis}(${container})`,
      `Float.floatToIntBits(m.getLayoutAlignment${axis}(p))+":"+(int)(100*m.getLayoutAlignment${axis}(p))`
    );
  }
  f(
    `layoutContainer(${container})`,
    'b.getX()+":"+b.getY()+":"+b.getWidth()',
    "p.setSize(90,60);m.layoutContainer(p);"
  );
  for (const [sig, call] of [
    [`invalidateLayout(${container})`, "invalidateLayout(p)"],
    [`addLayoutComponent(${component},java.lang.Object)`, "addLayoutComponent(a,null)"],
    [
      `addLayoutComponent(java.lang.String,${component})`,
      'addLayoutComponent("child",a)'
    ],
    [`removeLayoutComponent(${component})`, "removeLayoutComponent(a)"]
  ]) {
    f(
      sig,
      "m.preferredLayoutSize(p).width",
      `m.preferredLayoutSize(p);a.setPreferredSize(new ${dim}(55,20));m.${call};`
    );
  }
}
const rs = `var r=new ${sr}(4,10,20,0.25f);`,
  req = family(sr, rs);
req("SizeRequirements()", "r.alignment==0.5f", "", `var r=new ${sr}();`);
req("SizeRequirements(int,int,int,float)", "r.maximum-r.minimum");
for (const k of ["minimum", "maximum", "preferred", "alignment"]) {
  req(k, k === "alignment" ? "(int)(100*r.alignment)" : "r." + k);
}
req("toString()", "r.toString()");
const parts = `var a=new ${sr}[]{r,new ${sr}(6,10,20,0.5f)};`;
for (const k of ["Tiled", "Aligned"]) {
  const total = `${sr}.get${k}SizeRequirements(a)`;
  req(`get${k}SizeRequirements(${sr}[])`, total + ".preferred", parts);
  for (const flag of [false, true]) {
    req(
      `calculate${k}Positions(int,${sr},${sr}[],int[],int[]${flag ? ",boolean" : ""})`,
      'x[0]+":"+x[1]+":"+w[0]+":"+w[1]',
      parts +
        `int[] x={0,0};int[] w={0,0};${sr}.calculate${k}Positions(30,${total},a,x,w${flag ? ",false" : ""});`
    );
  }
}
const sp = family(spring, `var a=${spring}.constant(2,5,12);`);
sp("constant(int)", `${spring}.constant(9).getMaximumValue()`);
sp("constant(int,int,int)", "a.getPreferredValue()");
for (const op of [
  "getValue",
  "getMinimumValue",
  "getMaximumValue",
  "getPreferredValue"
]) {
  sp(op + "()", `a.${op}()`);
}
sp("setValue(int)", "a.getValue()", "a.setValue(9);");
sp(`minus(${spring})`, `${spring}.minus(a).getMinimumValue()`);
sp(`scale(${spring},float)`, `${spring}.scale(a,-2.0f).getMaximumValue()`);
for (const op of ["max", "sum"]) {
  sp(
    `${op}(${spring},${spring})`,
    `${spring}.${op}(a,${spring}.constant(8)).getValue()`
  );
}
for (const op of ["width", "height"]) {
  sp(
    `${op}(${component})`,
    `${spring}.${op}(${box}.createRigidArea(new ${dim}(22,16))).getPreferredValue()`
  );
}
