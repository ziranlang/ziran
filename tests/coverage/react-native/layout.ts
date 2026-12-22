import type { Case } from "./case.ts";

/* Boxes with one style under test each. React Native lays them out with Yoga, which
 * reference/yoga.ts runs. The probe mounts the same boxes and measures them. */
export type Box = {
  as?: "View" | "Text" | "Image";
  style: Record<string, any>;
  children?: Box[];
};
export type Scene = { id: string; covers: string[]; root: Box };

const names: Record<string, string> = {
  View: "ViewStyle",
  Text: "TextStyle",
  Image: "ImageStyle"
};
const small = { width: 30, height: 20 };
const sibling: Box = { style: small };
const scenes: Scene[] = [];

const add = (type: string, style: string, value: any, root: Box, note = "") => {
  root.style = { width: 200, height: 160, ...root.style };
  scenes.push({
    id: `${names[type]}.${style}=${value}${note}`,
    covers: [`${names[type]}.${style}`],
    root
  });
};

const sides = ["", "Horizontal", "Vertical", "Left", "Top", "Right", "Bottom"];
const logical = ["Start", "End", "Inline", "InlineStart", "InlineEnd"];
const blocks = ["Block", "BlockStart", "BlockEnd"];
const edges = [...sides, ...logical, ...blocks];

const leaf = (type: any, style: string, value: any, rest: any, root: any = {}) =>
  add(type, style, value, {
    style: root,
    children: [{ as: type, style: { ...rest, [style]: value } }, sibling]
  });

for (const type of ["View", "Text", "Image"]) {
  leaf(type, "width", 50, { height: 20 });
  leaf(type, "width", "50%", { height: 20 });
  leaf(type, "height", 24, { width: 20 });
  leaf(type, "height", "25%", { width: 20 });
  leaf(type, "minWidth", 40, { width: 10, height: 20 });
  leaf(type, "maxWidth", 60, { width: 90, height: 20 });
  leaf(type, "minHeight", 40, { width: 10, height: 20 });
  leaf(type, "maxHeight", 30, { width: 10, height: 50 });
  leaf(type, "aspectRatio", 2, { width: 60 });
  leaf(type, "flex", 1, {});
  leaf(type, "flexGrow", 2, { height: 20 });
  leaf(type, "flexShrink", 1, { height: 200 });
  leaf(type, "flexBasis", 70, {});
  leaf(type, "flexBasis", "50%", {});
  for (const value of ["flex-start", "flex-end", "center", "stretch"]) {
    leaf(type, "alignSelf", value, value === "stretch" ? { height: 20 } : small);
  }
  leaf(type, "display", "none", small);
  leaf(type, "position", "absolute", { ...small, top: 10, left: 12 });
  leaf(type, "position", "relative", { ...small, top: 10, left: 12 });
  for (const edge of edges) {
    leaf(type, `margin${edge}`, 12, small, { flexDirection: "row" });
  }
  leaf(type, "margin", "auto", small);
  const place = { ...small, position: "absolute" };
  for (const edge of ["top", "right", "bottom", "left", "start", "end"]) {
    leaf(type, edge, 14, place);
  }
  leaf(type, "left", "25%", place);
  for (const edge of ["", ...logical.slice(2), ...blocks]) {
    // Opposite edges stretch a box without a size.
    const both = edge === "" || edge === "Inline" || edge === "Block";
    leaf(type, `inset${edge}`, 14, both ? { position: "absolute" } : place);
  }
}

const inner = (style: string, value: any, rest: any, children?: Box[], note = "") =>
  add(
    "View",
    style,
    value,
    { style: { ...rest, [style]: value }, children: children ?? [sibling, sibling] },
    note
  );
for (const edge of edges) {
  inner(`padding${edge}`, 12, {}, [{ style: { flex: 1 } }]);
}
inner("padding", "10%", {}, [{ style: { flex: 1 } }]);
for (const edge of ["", "Left", "Top", "Right", "Bottom", "Start", "End"]) {
  inner(`border${edge}Width`, 6, {}, [{ style: { flex: 1 } }]);
}
for (const value of ["row", "row-reverse", "column", "column-reverse"]) {
  inner("flexDirection", value, {});
}
for (const value of [
  "flex-start",
  "flex-end",
  "center",
  "space-between",
  "space-around",
  "space-evenly"
]) {
  inner("justifyContent", value, {});
}
for (const value of ["flex-start", "flex-end", "center", "stretch"]) {
  inner("alignItems", value, {}, [{ style: { height: 20 } }, sibling]);
}
const wide = { style: { width: 80, height: 30 } };
const lines = [wide, wide, wide];
for (const value of ["wrap", "nowrap", "wrap-reverse"]) {
  inner("flexWrap", value, { flexDirection: "row" }, lines);
}
for (const value of [
  "flex-start",
  "flex-end",
  "center",
  "stretch",
  "space-between",
  "space-around",
  "space-evenly"
]) {
  inner("alignContent", value, { flexDirection: "row", flexWrap: "wrap" }, lines);
}
for (const style of ["gap", "rowGap", "columnGap"]) {
  inner(style, 10, { flexDirection: "row", flexWrap: "wrap" }, lines);
}
for (const value of ["border-box", "content-box"]) {
  inner("boxSizing", value, { padding: 10, borderWidth: 2 }, [{ style: { flex: 1 } }]);
}
for (const value of ["ltr", "rtl"]) {
  inner("direction", value, { flexDirection: "row" });
}

export { scenes };

/** READ returns each box of every scene as [x, y, width, height], placed relative to
 * the first. */
export const layout = (read: () => any): Case[] => {
  let boxes: any = null;
  return scenes.map((scene) => ({
    id: scene.id,
    covers: scene.covers,
    run: async () => {
      boxes ??= await read();
      return boxes[scene.id];
    }
  }));
};
