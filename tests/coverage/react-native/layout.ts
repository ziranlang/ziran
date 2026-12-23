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

const leaf = (
  type: any,
  style: string,
  value: any,
  rest: any,
  root: any = {},
  note = ""
) => {
  const child = { as: type, style: { ...rest, [style]: value } };
  add(type, style, value, { style: root, children: [child, sibling] }, note);
};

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
  leaf(type, "aspectRatio", 2, { height: 40 }, {}, " of a height");
  leaf(type, "aspectRatio", 2, {}, {}, " of the parent's width");
  leaf(type, "aspectRatio", 2, { width: 60 }, { flexDirection: "row" }, " in a row");
  const grid = { flexDirection: "row", height: "auto" };
  leaf(type, "aspectRatio", 1, { flex: 1 }, grid, " of a flex item");
  leaf(type, "aspectRatio", 2, { width: "50%", maxHeight: 30 }, {}, " with a limit");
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
const uneven = [wide, { style: { width: 80, height: 10 } }, wide];
for (const alignItems of ["flex-start", "flex-end", "center", "stretch"]) {
  const row = { flexDirection: "row", alignItems };
  inner("flexWrap", "wrap-reverse", row, uneven, ` with ${alignItems}`);
}
for (const style of ["gap", "rowGap", "columnGap"]) {
  inner(style, 10, { flexDirection: "row", flexWrap: "wrap" }, lines);
}
for (const value of ["border-box", "content-box"]) {
  inner("boxSizing", value, { padding: 10, borderWidth: 2 }, [{ style: { flex: 1 } }]);
}
// Positioned children lie inside the border but over the padding.
const placed = (style: any): Box => ({ style: { position: "absolute", ...style } });
const corners = [
  placed({ ...small, left: 0, top: 0 }),
  placed({ ...small, right: 5, bottom: 5 }),
  placed({ inset: 0 })
];
inner("borderWidth", 6, { padding: 10 }, corners, " around positioned boxes");
inner("padding", 10, {}, corners, " around positioned boxes");
// Yoga leaves the padding out of a percentage and out of a place that is not given.
const half = placed({ width: "50%", height: "50%", left: 0, top: 0 });
inner("padding", 10, {}, [half, placed(small)], " around a positioned percentage");
// Without a place, a positioned child stands where it would alone.
for (const flexDirection of ["row", "column", "row-reverse"]) {
  for (const place of ["flex-start", "center", "flex-end"]) {
    const box = {
      flexDirection,
      justifyContent: place,
      borderWidth: 3,
      paddingLeft: 14
    };
    const children = [sibling, placed({ ...small, marginTop: 4, marginRight: 6 })];
    inner(
      "alignItems",
      "center",
      box,
      children,
      ` around one alone, ${flexDirection} ${place}`
    );
    inner(
      "alignItems",
      "flex-end",
      box,
      children,
      ` around one alone, ${flexDirection} ${place}`
    );
  }
}
const part = placed({ width: "20%", height: "25%", left: "10%", bottom: "20%" });
inner("paddingLeft", 30, { paddingTop: 20 }, [part], " around a percentage of a place");
// A box without a size grows by its border and padding.
const auto = { style: { borderWidth: 6, padding: 10, alignSelf: "flex-start" } };
for (const flexDirection of ["row", "column"]) {
  const box = { style: { ...auto.style, flexDirection }, children: [sibling, sibling] };
  inner("borderWidth", 1, {}, [box, sibling], ` around a ${flexDirection}`);
}
inner(
  "alignItems",
  "stretch",
  { flexDirection: "row" },
  [{ style: { width: 20 } }],
  " in a row"
);
// A row stretches its children unless told otherwise, also when they hold a list.
const list = { style: { flex: 1, minHeight: 0 } };
const main = {
  style: { flex: 1, minWidth: 0 },
  children: [{ style: { height: 30 } }, list]
};
add(
  "View",
  "flex",
  1,
  { style: { flexDirection: "row" }, children: [{ style: { width: 20 } }, main] },
  " for a list in a row"
);
// Automatic margins share the free space of either axis.
const automatic = [
  { margin: "auto" },
  { marginHorizontal: "auto" },
  { marginVertical: "auto" },
  { marginLeft: "auto" },
  { marginRight: "auto" },
  { marginTop: "auto" },
  { marginBottom: "auto" }
];
for (const flexDirection of ["row", "row-reverse", "column", "column-reverse"]) {
  for (const margin of automatic) {
    const [style, value] = Object.entries(margin)[0];
    const item = { style: { ...small, [style]: value } };
    add(
      "View",
      style,
      value,
      {
        style: { flexDirection, justifyContent: "center" },
        children: [sibling, item, sibling]
      },
      ` in a ${flexDirection}`
    );
  }
}
// Contents taller than the ratio stick out.
const tall = {
  style: { width: 60, aspectRatio: 2 },
  children: [{ style: { height: 50 } }]
};
inner("aspectRatio", 1.25, {}, [tall, sibling], " around a taller box");
const search = { flex: 1, maxWidth: 60, height: 20, marginHorizontal: "auto" };
add(
  "View",
  "marginHorizontal",
  "auto",
  { style: { flexDirection: "row" }, children: [sibling, { style: search }, sibling] },
  " with a largest width"
);
for (const value of ["ltr", "rtl"]) {
  inner("direction", value, { flexDirection: "row" });
  inner("direction", value, { padding: 7 }, undefined, " in a column");
  inner("direction", value, { paddingLeft: 9 }, [placed(small)], " around one alone");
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
