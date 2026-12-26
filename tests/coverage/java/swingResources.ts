import type { Case } from "./cases.ts";

export const swingResources: Case[] = [];

function family(owner: string, setup = "") {
  return (sig: string, expression: string, action = "", initial = setup) => {
    const api = owner + "." + sig;
    swingResources.push({
      api,
      id: "swingResources-" + api,
      section: "",
      batch: true,
      setup: initial + action,
      expression
    });
  };
}

const sw = "javax.swing.",
  aw = "java.awt.",
  plaf = sw + "plaf.";
const metal = plaf + "metal.",
  steel = metal + "DefaultMetalTheme",
  ocean = metal + "OceanTheme",
  theme = metal + "MetalTheme",
  look = metal + "MetalLookAndFeel";
const colors =
  "AcceleratorForeground AcceleratorSelectedForeground Control ControlInfo ControlTextColor PrimaryControlInfo SystemTextColor UserTextColor HighlightedTextColor WindowTitleForeground WindowTitleInactiveForeground MenuForeground MenuSelectedForeground ControlHighlight PrimaryControlHighlight WindowBackground SeparatorBackground PrimaryControlDarkShadow SeparatorForeground FocusColor DesktopColor PrimaryControlShadow MenuSelectedBackground PrimaryControl TextHighlightColor WindowTitleBackground ControlDarkShadow ControlDisabled ControlShadow InactiveSystemTextColor WindowTitleInactiveBackground MenuBackground InactiveControlTextColor MenuDisabledForeground".split(
    " "
  );
for (const owner of [theme, look, steel, ocean]) {
  const receiver = owner === look ? look : "t";
  const f = family(
    owner,
    owner === look ? "" : `${owner} t=new ${owner === theme ? steel : owner}();`
  );
  for (const c of owner === ocean
    ? [
        "DesktopColor",
        "ControlTextColor",
        "InactiveControlTextColor",
        "MenuDisabledForeground"
      ]
    : owner === steel
      ? []
      : colors) {
    f(`get${c}()`, `${receiver}.get${c}().getRGB()`);
  }
  if (owner !== ocean) {
    for (const font of [
      "ControlText",
      "MenuText",
      "WindowTitle",
      "SystemText",
      "UserText",
      "SubText"
    ]) {
      const get = `${receiver}.get${font}Font()`;
      f(`get${font}Font()`, `${get}.getStyle()*100+${get}.getSize()`);
    }
  }
  if (owner !== look) {
    f("getName()", "t.getName()");
    if (owner !== theme) {
      f(owner.slice(metal.length) + "()", "t.getControl().getRGB()");
    }
  }
}
const laf = family(look, `var a=new ${look}();`);
laf("MetalLookAndFeel()", "a.getID()");
for (const op of [
  "getID",
  "getDescription",
  "getName",
  "isNativeLookAndFeel",
  "isSupportedLookAndFeel",
  "getSupportsWindowDecorations"
]) {
  laf(op + "()", `a.${op}()`);
}
laf("getCurrentTheme()", `${look}.getCurrentTheme().getName()`);
laf(
  `setCurrentTheme(${theme})`,
  "same",
  `var old=${look}.getCurrentTheme();var next=new ${steel}();${look}.setCurrentTheme(next);boolean same=${look}.getCurrentTheme()==next;${look}.setCurrentTheme(old);`
);
const info = sw + "UIManager.LookAndFeelInfo";
const inf = family(info, `var a=new ${info}("Custom","demo.Look");`);
inf("LookAndFeelInfo(java.lang.String,java.lang.String)", "a.getName()");
for (const op of ["getName", "getClassName", "toString"]) {
  inf(op + "()", `a.${op}()`);
}
const defaults = sw + "UIDefaults",
  manager = sw + "UIManager";
const d = family(defaults, `var a=new ${defaults}();`);
d("UIDefaults()", "a.size()");
d(
  "UIDefaults(int,float)",
  'a.getInt("k")',
  'a.put("k",9);',
  `var a=new ${defaults}(12,0.5f);`
);
d(
  "UIDefaults(java.lang.Object[])",
  'a.get("name")',
  "",
  `Object[] pairs={"name","entry"};var a=new ${defaults}(pairs);`
);
d(
  "putDefaults(java.lang.Object[])",
  'a.get("b")',
  'Object[] pairs={"a","value","b","entry"};a.putDefaults(pairs);'
);
for (const owner of [defaults, manager]) {
  const rec = owner === defaults ? "a" : manager;
  const f = family(owner, owner === defaults ? `var a=new ${defaults}();` : "");
  f(
    "put(java.lang.Object,java.lang.Object)",
    `${rec}.put("custom.old","new")`,
    `${rec}.put("custom.old","old");`
  );
  for (const [kind, v, read] of [
    ["", '"saved"', ""],
    ["String", '"text"', ""],
    ["Boolean", "true", ""],
    ["Int", "42", ""],
    ["Color", "new java.awt.Color(80,20,90)", ".getGreen()"],
    ["Dimension", "new java.awt.Dimension(14,21)", ".width"],
    ["Font", 'new java.awt.Font("Dialog",1,16)', ".getSize()"],
    ["Insets", "new java.awt.Insets(1,2,3,4)", ".right"],
    [
      "Border",
      "new javax.swing.border.EmptyBorder(1,3,4,5)",
      ".getBorderInsets(null).left"
    ],
    ["Icon", '"wrong type"', "==null"]
  ]) {
    for (const locale of [false, true]) {
      f(
        `get${kind}(java.lang.Object${locale ? ",java.util.Locale" : ""})`,
        `${rec}.get${kind}("custom.${kind}"${locale ? ",null" : ""})${read}`,
        `${rec}.put("custom.${kind}",${v});`
      );
    }
  }
}
family(manager)(
  "getDefaults()",
  `${manager}.getDefaults().getString("custom.value")`,
  `${manager}.put("custom.value","active");`
);
const listener =
  "int[] count={0};java.beans.PropertyChangeListener l=e->{count[0]++;};a.addPropertyChangeListener(l);";
d("getPropertyChangeListeners()", "a.getPropertyChangeListeners().length", listener);
d(
  "addPropertyChangeListener(java.beans.PropertyChangeListener)",
  "count[0]",
  listener + 'a.put("flag","on");a.put("flag","on");'
);
d(
  "removePropertyChangeListener(java.beans.PropertyChangeListener)",
  "count[0]",
  listener + 'a.removePropertyChangeListener(l);a.put("x","y");'
);
const color = "new java.awt.Color(20,40,60)",
  font = 'new java.awt.Font("Dialog",1,19)',
  empty = "new javax.swing.border.EmptyBorder(2,3,4,5)",
  border = "javax.swing.border.Border",
  wrapper = plaf + "BorderUIResource";

function resource(n: string, sig: string, args: string, read: string) {
  const owner = plaf + n + "UIResource";
  family(owner)(
    n.split(".").at(-1) + "UIResource(" + sig + ")",
    "r." + read,
    "",
    `var r=new ${owner}(${args});`
  );
}

resource("Color", "int", "123456", "getBlue()");
resource("Color", "int,int,int", "123,45,67", "getRed()");
resource("Color", "float,float,float", "0.5f,1.0f,0.0f", "getRGB()");
resource("Color", aw + "Color", "new java.awt.Color(1,2,3,78)", "getAlpha()");
resource("Font", aw + "Font", font, "getSize()");
resource("Font", "java.lang.String,int,int", '"Dialog",2,14', "isItalic()");
resource("Dimension", "int,int", "22,30", "height");
resource("Insets", "int,int,int,int", "1,2,3,4", "bottom");
resource("ActionMap", "", "", "size()");
resource("InputMap", "", "", "size()");
resource(
  "ComponentInputMap",
  sw + "JComponent",
  "new javax.swing.JPanel()",
  "getComponent()!=null"
);
resource("Border", border, empty, "getBorderInsets(null).right");
const b = family(wrapper, `var r=new ${wrapper}(${empty});`);
b("getBorderInsets(java.awt.Component)", "r.getBorderInsets(null).top");
b("isBorderOpaque()", "r.isBorderOpaque()");
for (const k of ["BlackLine", "Etched", "LoweredBevel", "RaisedBevel"]) {
  b(
    `get${k}BorderUIResource()`,
    `${wrapper}.get${k}BorderUIResource().getBorderInsets(null).top`
  );
}

function br(n: string, sig: string, args: string, read: string) {
  resource("BorderUIResource." + n + "Border", sig, args, read);
}

const c = aw + "Color",
  cc = c + "," + c,
  pair = color + "," + color;
br("Bevel", "int", "1", "getBevelType()");
br("Bevel", "int," + cc, "0," + pair, "getHighlightInnerColor().getBlue()");
br(
  "Bevel",
  "int," + cc + "," + cc,
  "0," + pair + "," + pair,
  "getShadowOuterColor().getRed()"
);
br("Empty", "int,int,int,int", "2,3,4,5", "getBorderInsets(null).bottom");
br(
  "Empty",
  aw + "Insets",
  "new java.awt.Insets(4,3,2,1)",
  "getBorderInsets(null).left"
);
br(
  "Compound",
  border + "," + border,
  empty + "," + empty,
  "getBorderInsets(null).left"
);
br("Line", c, color, "getThickness()");
br("Line", c + ",int", color + ",7", "getThickness()");
br("Matte", "int,int,int,int," + c, "1,2,3,4," + color, "getMatteColor().getBlue()");
for (const [sig, args] of [
  ["", ""],
  ["int", "0"],
  [cc, pair],
  ["int," + cc, "1," + pair]
]) {
  br("Etched", sig, args, "getEtchType()");
}
br("Titled", "java.lang.String", '"title"', "getTitle()");
br("Titled", border, empty, "getBorder().getBorderInsets(null).left");
let sig = border + ",java.lang.String",
  args = empty + ',"title"';
for (const [s, a, read] of [
  ["", "", "getTitle()"],
  [",int,int", ",1,2", "getTitlePosition()"],
  [",java.awt.Font", "," + font, "getTitleFont().getSize()"],
  ["," + c, "," + color, "getTitleColor().getBlue()"]
]) {
  sig += s;
  args += a;
  br("Titled", sig, args, read);
}
