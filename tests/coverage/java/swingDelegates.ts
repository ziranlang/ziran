import type { Case } from "./cases.ts";

export const swingDelegates: Case[] = [];
const sw = "javax.swing.",
  p = sw + "plaf.";

function check(api: string, setup: string, expression: string) {
  swingDelegates.push({
    api,
    setup,
    expression,
    id: "swingDelegates-" + api,
    batch: true,
    section: ""
  });
}

const basic =
  "Button CheckBoxMenuItem CheckBox ColorChooser ComboBox DesktopIcon DesktopPane EditorPane FileChooser FormattedTextField InternalFrame Label List MenuBar MenuItem Menu OptionPane Panel PasswordField PopupMenuSeparator PopupMenu ProgressBar RadioButtonMenuItem RadioButton RootPane ScrollBar ScrollPane Separator Slider Spinner SplitPane TabbedPane TableHeader Table TextArea TextField TextPane ToggleButton ToolBarSeparator ToolBar ToolTip Tree Viewport".split(
    " "
  );
const metal =
  "Button CheckBox ComboBox DesktopIcon FileChooser InternalFrame Label MenuBar PopupMenuSeparator ProgressBar RadioButton RootPane ScrollBar ScrollPane Separator Slider SplitPane TabbedPane TextField ToggleButton ToolBar ToolTip Tree".split(
    " "
  );
const multi =
  "Button ColorChooser ComboBox DesktopIcon DesktopPane FileChooser InternalFrame Label List MenuBar MenuItem OptionPane Panel PopupMenu ProgressBar RootPane ScrollBar ScrollPane Separator Slider Spinner SplitPane TabbedPane TableHeader Table Text ToolBar ToolTip Tree Viewport".split(
    " "
  );
const synth = basic.filter(
  (x) => !["FileChooser", "PopupMenuSeparator", "ToolBarSeparator"].includes(x)
);

function component(role: string) {
  const name =
    sw +
    (role === "DesktopIcon"
      ? "JInternalFrame.JDesktopIcon"
      : role === "Text"
        ? "JTextField"
        : role === "TableHeader"
          ? "table.JTableHeader"
          : role === "PopupMenuSeparator"
            ? "JPopupMenu.Separator"
            : role === "ToolBarSeparator"
              ? "JToolBar.Separator"
              : "J" + role);
  return `${name} c=new ${name}(${role === "DesktopIcon" ? "new javax.swing.JInternalFrame()" : ""});`;
}
// Static factories share only selected stateless delegates. Multi factories
// return the primary look and feel's delegate when no auxiliary LAF is set.
for (const [family, roles] of Object.entries({
  Basic: basic,
  Metal: metal,
  Multi: multi,
  Synth: synth
})) {
  for (const role of roles) {
    const type = family + role + "UI",
      owner = p + family.toLowerCase() + "." + type;
    const factory = owner + ".createUI(c)";
    if (role !== "TableHeader" || family !== "Multi") {
      check(
        owner + ".createUI(javax.swing.JComponent)",
        component(role) + `javax.swing.plaf.ComponentUI u=${factory};`,
        `u.getClass().getName()+":"+(u==${factory})`
      );
    }
    const takesComponent =
      (role === "InternalFrame" ||
        role === "FileChooser" ||
        (role === "Slider" && family === "Synth")) &&
      family !== "Multi";
    const setup =
      (takesComponent ? component(role) : "") +
      `${owner} u=new ${owner}(${takesComponent ? "c" : ""});`;
    const sig =
      owner + "." + type + "(" + (takesComponent ? sw + "J" + role : "") + ")";
    if (family !== "Synth" || !takesComponent) {
      if (family === "Multi") {
        check(sig, setup, 'u.getClass().getName()+":"+(u.getUIs()==null)');
      } else {
        check(
          sig,
          setup +
            "javax.swing.JPanel target=new javax.swing.JPanel();target.setSize(13,7);",
          'u.getClass().getName()+":"+u.contains(target,12,6)+":"+u.contains(target,13,6)'
        );
      }
    }
    if (family === "Multi") {
      check(owner + ".getUIs()", setup, "u.getUIs()==null");
    }
  }
}
check(
  p + "basic.BasicSliderUI.BasicSliderUI(javax.swing.JSlider)",
  component("Slider") +
    "javax.swing.plaf.basic.BasicSliderUI u=new javax.swing.plaf.basic.BasicSliderUI(c);",
  "u.getClass().getName()"
);
for (const role of multi) {
  if (role === "TableHeader") {
    continue;
  }
  const owner =
    sw +
    (role === "Button"
      ? "AbstractButton"
      : role === "DesktopIcon"
        ? "JInternalFrame.JDesktopIcon"
        : role === "Text"
          ? "text.JTextComponent"
          : "J" + role);
  const start = component(role);
  if (role !== "MenuItem") {
    check(
      owner + ".getUI()",
      start + `${owner} view=c;`,
      "view.getUI().getClass().getName()"
    );
  }
  if (role !== "ToolTip" && role !== "FileChooser") {
    const basicType = p + "basic.Basic" + (role === "Text" ? "TextField" : role) + "UI";
    check(
      owner + `.setUI(${p}${role}UI)`,
      start +
        `${owner} view=c;${basicType} u=new ${basicType}(${role === "InternalFrame" ? "c" : ""});view.setUI(u);`,
      "view.getUI()==u"
    );
  }
  check(
    owner + ".updateUI()",
    start +
      `${owner} view=c;javax.swing.plaf.ComponentUI old=view.getUI();view.updateUI();`,
    'view.getUI().getClass().getName()+":"+(old==view.getUI())'
  );
}
for (const role of [
  "Button",
  "CheckBox",
  "Menu",
  "PasswordField",
  "RadioButton",
  "ToggleButton"
]) {
  check(
    sw + "J" + role + ".updateUI()",
    component(role) + "c.updateUI();",
    "c.getUI().getClass().getName()"
  );
}
check(
  sw + "JComponent.getUI()",
  component("Label") + "javax.swing.JComponent b=c;",
  "b.getUI().getClass().getName()"
);
check(
  sw + "UIManager.getUI(javax.swing.JComponent)",
  component("Button"),
  "javax.swing.UIManager.getUI(c)==c.getUI()"
);
check(
  sw + "UIDefaults.getUI(javax.swing.JComponent)",
  component("Panel"),
  "javax.swing.UIManager.getDefaults().getUI(c)==c.getUI()"
);
const panel = component("Panel") + "javax.swing.plaf.ComponentUI u=c.getUI();";
check(
  p + "ComponentUI.contains(javax.swing.JComponent,int,int)",
  panel + "c.setSize(13,17);",
  "u.contains(c,12,16)&&!u.contains(c,13,16)&&!u.contains(c,-1,0)"
);
check(
  p + "ComponentUI.getAccessibleChildrenCount(javax.swing.JComponent)",
  panel + "c.add(new javax.swing.JLabel());c.add(new javax.swing.JButton());",
  "u.getAccessibleChildrenCount(c)"
);
check(
  p + "ComponentUI.getAccessibleChild(javax.swing.JComponent,int)",
  panel + "javax.swing.JLabel child=new javax.swing.JLabel();c.add(child);",
  "u.getAccessibleChild(c,0)==child"
);
check(
  p + "ComponentUI.getBaseline(javax.swing.JComponent,int,int)",
  panel,
  "u.getBaseline(c,76,43)"
);
const toolbar = p + "basic.BasicToolBarUI";
for (const role of ["DockingColor", "FloatingColor"]) {
  const setup = `${toolbar} u=new ${toolbar}();java.awt.Color color=new java.awt.Color(23,42,18);u.set${role}(color);`;
  check(toolbar + `.set${role}(java.awt.Color)`, setup, `u.get${role}()==color`);
  check(toolbar + `.get${role}()`, setup, `u.get${role}().getRGB()`);
}
