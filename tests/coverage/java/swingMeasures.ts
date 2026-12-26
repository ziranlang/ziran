import type { Case } from "./cases.ts";

export const swingMeasures: Case[] = [];

function family(owner: string, start = "") {
  return (sig: string, expression: string, action = "", initial = start) => {
    const api = owner + "." + sig;
    swingMeasures.push({
      api,
      id: "swingMeasures-" + api,
      setup: initial + action,
      expression,
      section: "",
      batch: true
    });
  };
}

const sw = "javax.swing.",
  p = sw + "plaf.",
  basic = p + "basic.",
  metal = p + "metal.",
  aw = "java.awt.";
const sizes = sw + "SizeSequence",
  arr = "new int[]{3,0,6,11}",
  seq = family(sizes, `${sizes} s=new ${sizes}(${arr});`);
for (const [sig, args] of [
  ["", ""],
  ["int", "4"],
  ["int,int", "5,3"],
  ["int[]", arr]
]) {
  seq(
    `SizeSequence(${sig})`,
    's.getSizes().length+":"+s.getPosition(4)',
    "",
    `${sizes} s=new ${sizes}(${args});`
  );
}
seq("getSizes()", "s.getSizes()[2]", "int[] a=s.getSizes();a[2]=19;");
seq(
  "setSizes(int[])",
  "s.getPosition(3)",
  "int[] a=new int[]{1,7,4};s.setSizes(a);a[1]=55;"
);
seq("getPosition(int)", 's.getPosition(3)+":"+s.getPosition(9)');
seq("getIndex(int)", 's.getIndex(3)+":"+s.getIndex(8)+":"+s.getIndex(20)');
seq("getSize(int)", 's.getSize(1)+":"+s.getSize(2)');
seq("setSize(int,int)", "s.getPosition(3)", "s.setSize(1,14);");
seq(
  "insertEntries(int,int,int)",
  's.getIndex(12)+":"+s.getPosition(6)',
  "s.insertEntries(1,2,5);"
);
seq(
  "removeEntries(int,int)",
  's.getSize(1)+":"+s.getPosition(2)',
  "s.removeEntries(1,2);"
);
const tips = sw + "ToolTipManager",
  tt = family(tips, `${tips} t=${tips}.sharedInstance();`);
tt("sharedInstance()", `t==${tips}.sharedInstance()`);
for (const [key, value] of [
  ["InitialDelay", "126"],
  ["ReshowDelay", "83"],
  ["DismissDelay", "951"],
  ["LightWeightPopupEnabled", "false"],
  ["Enabled", "false"]
]) {
  const bool = value === "false",
    method = (bool ? "is" : "get") + key + "()";
  tt(method, `t.${method}`);
  tt(`set${key}(${bool ? "boolean" : "int"})`, `t.${method}`, `t.set${key}(${value});`);
}
const color = "java.awt.Color.red",
  dim = "java.awt.Dimension",
  size = "new java.awt.Dimension(42,13)";
for (const owner of [
  basic + "BasicArrowButton",
  metal + "MetalScrollButton",
  sw + "JToolBar.Separator"
]) {
  const arrow = owner.endsWith("ArrowButton"),
    sep = owner.endsWith("Separator");
  const name = owner.split(".").pop();
  const f = family(
    owner,
    `${owner} b=new ${owner}(${arrow ? "3" : sep ? size : "3,22,true"});`
  );
  for (const k of ["Minimum", "Preferred", "Maximum"]) {
    f("get" + k + "Size()", 'd.width+":"+d.height', `${dim} d=b.get${k}Size();`);
  }
  if (arrow) {
    f("BasicArrowButton(int)", "b.getDirection()");
    f(
      "BasicArrowButton(int,java.awt.Color,java.awt.Color,java.awt.Color,java.awt.Color)",
      "b.getBackground().getRed()",
      "",
      `${owner} b=new ${owner}(5,${[color, color, color, color].join(",")});`
    );
    f("getDirection()", "b.getDirection()", "b.setDirection(7);");
    f("setDirection(int)", "b.getDirection()", "b.setDirection(1);");
    f("isFocusTraversable()", "b.isFocusTraversable()");
  } else if (sep) {
    f("Separator()", "b.getSeparatorSize().width", "", `${owner} b=new ${owner}();`);
    f("Separator(java.awt.Dimension)", "b.getSeparatorSize().height");
    f(
      "setSeparatorSize(java.awt.Dimension)",
      "b.getPreferredSize().height",
      "b.setSeparatorSize(new java.awt.Dimension(3,27));"
    );
    f("getSeparatorSize()", "b.getSeparatorSize().width");
    f("getUIClassID()", "b.getUIClassID()");
  } else {
    f(name + "(int,int,boolean)", "b.getPreferredSize().width");
    f("getButtonWidth()", "b.getButtonWidth()");
    f(
      "setFreeStanding(boolean)",
      "b.getPreferredSize().width",
      "b.setFreeStanding(false);"
    );
  }
}
const popup = sw + "JPopupMenu.Separator",
  ps = family(popup, `${popup} b=new ${popup}();`);
ps("Separator()", "b.getOrientation()");
ps("getUIClassID()", "b.getUIClassID()");
const button =
  "javax.swing.JButton c=new javax.swing.JButton();c.setMargin(new java.awt.Insets(4,5,6,7));";
const insets = 'i.top+":"+i.left+":"+i.bottom+":"+i.right';
for (const isMetal of [false, true]) {
  const owner = isMetal ? metal + "MetalBorders" : basic + "BasicBorders";
  const factory = family(owner, button);
  for (const k of (isMetal
    ? "Button DesktopIcon Text TextField ToggleButton"
    : "Button InternalFrame MenuBar ProgressBar RadioButton SplitPane SplitPaneDivider TextField ToggleButton"
  ).split(" ")) {
    const m = "get" + k + "Border()";
    factory(
      m,
      insets + '+":"+b.isBorderOpaque()+":"+(b==' + owner + "." + m + ")",
      `javax.swing.border.Border b=${owner}.${m};java.awt.Insets i=b.getBorderInsets(c);`
    );
  }
  for (const k of (isMetal
    ? "Button Flush3D InternalFrame MenuBar MenuItem OptionDialog Palette PopupMenu RolloverButton ScrollPane TableHeader TextField ToggleButton ToolBar"
    : "Button Field Margin MenuBar RadioButton RolloverButton SplitPane ToggleButton"
  ).split(" ")) {
    const name = k + "Border",
      type = owner + "." + name,
      n = isMetal || k === "Margin" ? 0 : k === "MenuBar" || k === "SplitPane" ? 2 : 4;
    const comp =
      k === "Field"
        ? "javax.swing.JTextField c=new javax.swing.JTextField();c.setMargin(new java.awt.Insets(1,2,3,4));"
        : k === "ToolBar"
          ? "javax.swing.JToolBar c=new javax.swing.JToolBar();c.setMargin(new java.awt.Insets(1,2,3,4));"
          : button;
    const f = family(
      type,
      comp + `${type} b=new ${type}(${Array(n).fill(color).join(",")});`
    );
    f(
      name +
        "(" +
        Array(n)
          .fill(aw + "Color")
          .join(",") +
        ")",
      insets,
      "java.awt.Insets i=b.getBorderInsets(c);"
    );
    if (k === "SplitPane") {
      f(
        "getBorderInsets(java.awt.Component)",
        insets,
        "java.awt.Insets i=b.getBorderInsets(c);"
      );
      f("isBorderOpaque()", "b.isBorderOpaque()");
    } else if (
      k !== "RolloverButton" &&
      !(isMetal && ["TextField", "ToggleButton"].includes(k))
    ) {
      f(
        "getBorderInsets(java.awt.Component,java.awt.Insets)",
        insets + '+":"+(i==out)',
        "java.awt.Insets out=new java.awt.Insets(8,9,10,11);java.awt.Insets i=b.getBorderInsets(c,out);"
      );
    }
  }
}
const icon = `javax.swing.Icon icon=${metal}MetalIconFactory.getTreeLeafIcon();`;
for (const resource of [true, false]) {
  const name = resource ? "MatteBorderUIResource" : "MatteBorder",
    type = (resource ? p + "BorderUIResource." : sw + "border.") + name;
  const f = family(type, icon);
  for (const [sig, args] of [
    ["", ""],
    ["int,int,int,int,", "1,2,3,4,"],
    ["java.awt.Insets,", "new java.awt.Insets(3,2,5,1),"]
  ]) {
    if (!resource || !sig.startsWith("java")) {
      f(
        name + "(" + sig + "javax.swing.Icon)",
        insets + '+":"+(b.getTileIcon()==icon)',
        `${type} b=new ${type}(${args}icon);java.awt.Insets i=b.getBorderInsets(null);`
      );
    }
  }
}
family(sw + "BorderFactory", icon)(
  "createMatteBorder(int,int,int,int,javax.swing.Icon)",
  "javax.swing.BorderFactory.createMatteBorder(2,3,4,5,icon).getTileIcon()==icon"
);
const margin = family(
  sw + "AbstractButton",
  button + "javax.swing.AbstractButton b=c;"
);
margin("getMargin()", "b.getMargin().bottom");
margin(
  "setMargin(java.awt.Insets)",
  "b.getMargin().left",
  "b.setMargin(new java.awt.Insets(3,8,9,2));"
);
family(sw + "JPopupMenu")(
  "getMargin()",
  "new javax.swing.JPopupMenu().getMargin().left"
);
for (const type of [
  p + "synth.SynthLookAndFeel",
  p + "nimbus.NimbusLookAndFeel",
  p + "multi.MultiLookAndFeel",
  sw + "LookAndFeel"
]) {
  const base = type === sw + "LookAndFeel",
    nimbus = type.includes("nimbus");
  const f = family(
    type,
    `${type} look=new ${base ? metal + "MetalLookAndFeel" : type}();`
  );
  if (!base) {
    f(type.split(".").pop() + "()", "look.toString()");
  } else {
    f("toString()", "look.toString()");
  }
  for (const m of [
    "getName",
    "getDescription",
    "getID",
    ...(nimbus ? [] : ["isNativeLookAndFeel", "isSupportedLookAndFeel"]),
    ...(nimbus || type.includes("synth") ? ["shouldUpdateStyleOnAncestorChanged"] : [])
  ]) {
    f(m + "()", `look.${m}()`);
  }
}
