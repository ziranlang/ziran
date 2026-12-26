import type { Case } from "./cases.ts";

export const swingIcons: Case[] = [];

function check(api: string, setup: string, expression: string) {
  swingIcons.push({
    api,
    id: "swingIcons-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

const sw = "javax.swing.",
  p = sw + "plaf.",
  metal = p + "metal.MetalIconFactory",
  basic = p + "basic.BasicIconFactory";
const common =
  "CheckBoxIcon CheckBoxMenuItemIcon MenuArrowIcon MenuItemArrowIcon MenuItemCheckIcon RadioButtonIcon RadioButtonMenuItemIcon";
for (const factory of [basic, metal]) {
  const names =
    common +
    (factory === basic
      ? " EmptyFrameIcon"
      : " FileChooserDetailViewIcon FileChooserHomeFolderIcon FileChooserListViewIcon FileChooserNewFolderIcon FileChooserUpFolderIcon HorizontalSliderThumbIcon InternalFrameAltMaximizeIcon InternalFrameCloseIcon InternalFrameDefaultMenuIcon InternalFrameMaximizeIcon InternalFrameMinimizeIcon TreeComputerIcon TreeControlIcon TreeFloppyDriveIcon TreeFolderIcon TreeHardDriveIcon TreeLeafIcon VerticalSliderThumbIcon");
  for (const name of names.split(" ")) {
    const arg =
      name === "TreeControlIcon"
        ? "boolean"
        : name.startsWith("InternalFrame") && name !== "InternalFrameDefaultMenuIcon"
          ? "int"
          : "";
    const method =
      factory + "." + (name === "EmptyFrameIcon" ? "create" : "get") + name;
    const call =
      method + "(" + (arg === "boolean" ? "true" : arg === "int" ? "23" : "") + ")";
    check(
      method + "(" + arg + ")",
      `javax.swing.Icon i=${call};`,
      `i==null?"none":i.getIconWidth()+":"+i.getIconHeight()+":"+(i==${call})`
    );
  }
}
for (const name of [
  "FileIcon16",
  "FolderIcon16",
  "PaletteCloseIcon",
  "TreeControlIcon",
  "TreeFolderIcon",
  "TreeLeafIcon"
]) {
  const owner = metal + "." + name,
    tree = name === "TreeControlIcon";
  const setup = `${owner} i=new ${owner}(${tree ? "false" : ""});`;
  check(
    owner + "." + name + "(" + (tree ? "boolean" : "") + ")",
    setup,
    "i.getIconWidth()*100+i.getIconHeight()"
  );
  if (!["TreeFolderIcon", "TreeLeafIcon"].includes(name)) {
    for (const dim of ["Width", "Height"]) {
      check(owner + `.getIcon${dim}()`, setup, `i.getIcon${dim}()`);
    }
  }
  if (!tree && name !== "PaletteCloseIcon") {
    for (const method of ["getShift", "getAdditionalHeight"]) {
      check(owner + "." + method + "()", setup, `i.${method}()`);
    }
  }
}
const start = `javax.swing.Icon i=${metal}.getTreeLeafIcon();`;
const resource = p + "IconUIResource",
  wrapped = start + `${resource} r=new ${resource}(i);`;
check(
  resource + ".IconUIResource(javax.swing.Icon)",
  wrapped,
  "r.getIconHeight()==i.getIconHeight()"
);
for (const dim of ["Width", "Height"]) {
  check(sw + `Icon.getIcon${dim}()`, start, `i.getIcon${dim}()`);
  check(resource + `.getIcon${dim}()`, wrapped, `r.getIcon${dim}()`);
}
for (const name of [
  "JButton",
  "JCheckBox",
  "JRadioButton",
  "JToggleButton",
  "JMenuItem",
  "JRadioButtonMenuItem",
  "JCheckBoxMenuItem",
  "JLabel"
]) {
  const owner = sw + name;
  for (const text of [false, true]) {
    for (const extra of [false, true]) {
      if (
        name === "JLabel"
          ? text && !extra
          : extra &&
            (name === "JButton" ||
              name === "JMenuItem" ||
              (name === "JCheckBoxMenuItem" && !text))
      ) {
        continue;
      }
      const label = name === "JLabel";
      const signature =
        (text ? "java.lang.String," : "") +
        "javax.swing.Icon" +
        (extra ? (label ? ",int" : ",boolean") : "");
      const args =
        (text ? '"leaf",' : "") + "i" + (extra ? (label ? ",4" : ",true") : "");
      check(
        `${owner}.${name}(${signature})`,
        start + `${owner} b=new ${owner}(${args});`,
        '(b.getIcon()==i)+":"+b.getText()+":"+' +
          (label ? "b.getHorizontalAlignment()" : "b.isSelected()")
      );
    }
  }
}
for (const name of ["AbstractButton", "JLabel"]) {
  const setup =
    start +
    `${sw + name} b=new javax.swing.${name === "JLabel" ? "JLabel" : "JButton"}();`;
  for (const prop of name === "JLabel"
    ? ["Icon", "DisabledIcon"]
    : [
        "Icon",
        "DisabledIcon",
        "DisabledSelectedIcon",
        "RolloverIcon",
        "RolloverSelectedIcon",
        "PressedIcon",
        "SelectedIcon"
      ]) {
    const set = setup + `b.set${prop}(i);`;
    check(sw + name + `.set${prop}(javax.swing.Icon)`, set, `b.get${prop}()==i`);
    check(sw + name + `.get${prop}()`, set, `b.get${prop}().getIconHeight()`);
  }
}
const tree = p + "basic.BasicTreeUI";
for (const key of [
  "LeftChildIndent",
  "RightChildIndent",
  "ExpandedIcon",
  "CollapsedIcon"
]) {
  const icon = key.endsWith("Icon");
  const setup =
    start +
    `${tree} u=new ${tree}();javax.swing.JTree t=new javax.swing.JTree();t.setUI(u);u.set${key}(${icon ? "i" : "19"});`;
  check(
    tree + `.set${key}(${icon ? "javax.swing.Icon" : "int"})`,
    setup,
    `u.get${key}()==${icon ? "i" : "19"}`
  );
  check(
    tree + `.get${key}()`,
    setup,
    `u.get${key}()` + (icon ? ".getIconHeight()" : "")
  );
}
