import type { Case } from "./case.ts";

// Each host gets one declaration twice in opposite orders. The nested array
// and the false entry exercise the renderer's cascade, including style aliases.
type Pair = [any, any];
const lengths: Pair = [7, 13],
  colors: Pair = ["#2374ac", "#be5371"];
const common: Record<string, Pair> = {
  backgroundColor: colors,
  borderStyle: ["dotted", "dashed"],
  opacity: [0.25, 0.75],
  zIndex: [3, 8],
  overflow: ["visible", "hidden"],
  pointerEvents: ["box-none", "box-only"],
  outlineColor: colors,
  outlineWidth: lengths,
  outlineOffset: lengths,
  outlineStyle: ["dashed", "solid"],
  transform: [
    [{ translateX: 9 }, { rotate: "15deg" }, { scale: 2 }],
    [{ rotate: "30deg" }, { translateY: 7 }, { scale: 3 }]
  ]
};
for (const side of [
  "",
  "Left",
  "Right",
  "Top",
  "Bottom",
  "Start",
  "End",
  "Block",
  "BlockStart",
  "BlockEnd"
]) {
  common[`border${side}Color`] = colors;
}
for (const corner of [
  "",
  "TopLeft",
  "TopRight",
  "BottomLeft",
  "BottomRight",
  "TopStart",
  "TopEnd",
  "BottomStart",
  "BottomEnd",
  "StartStart",
  "StartEnd",
  "EndStart",
  "EndEnd"
]) {
  common[`border${corner}Radius`] = lengths;
}
const leaf: Record<string, Pair> = {
  flexDirection: ["row", "column-reverse"],
  flexWrap: ["nowrap", "wrap"],
  alignItems: ["center", "flex-end"],
  alignContent: ["center", "flex-start"],
  justifyContent: ["space-between", "center"],
  gap: lengths,
  rowGap: lengths,
  columnGap: lengths,
  direction: ["rtl", "ltr"],
  boxSizing: ["content-box", "border-box"]
};
for (const side of ["", "Left", "Right", "Top", "Bottom", "Start", "End"]) {
  leaf[`border${side}Width`] = lengths;
}
for (const side of [
  "",
  "Left",
  "Right",
  "Top",
  "Bottom",
  "Start",
  "End",
  "Horizontal",
  "Vertical",
  "Inline",
  "InlineStart",
  "InlineEnd",
  "Block",
  "BlockStart",
  "BlockEnd"
]) {
  leaf[`padding${side}`] = lengths;
}
const text: Record<string, Pair> = {
  color: colors,
  fontSize: [14, 22],
  fontStyle: ["italic", "normal"],
  fontFamily: ["serif", "monospace"],
  fontWeight: ["400", "700"],
  letterSpacing: [1, 3],
  lineHeight: [22, 32],
  textAlign: ["center", "right"],
  textDecorationLine: ["underline", "line-through"],
  textTransform: ["uppercase", "lowercase"],
  fontVariant: [["small-caps"], ["tabular-nums", "lining-nums"]]
};
export const styleControls = ["View", "Text", "Image"];
const pairs: Record<string, Record<string, Pair>> = {
  View: common,
  Text: { ...common, ...leaf, ...text },
  Image: { ...common, ...leaf }
};
export const styleTag = (name: string) => 14001 + 10 * styleControls.indexOf(name);

export function styledTree(R: any, create: any, name: string) {
  const children: any[] = [];
  for (const key of Object.keys(pairs[name])) {
    const values = pairs[name][key];
    for (const index of [0, 1]) {
      const id = `cascade-${name}-${key}-${index}`;
      const props: any = {
        nativeID: id,
        key: id,
        style: [{ [key]: values[1 - index] }, false, [null, { [key]: values[index] }]]
      };
      if (name === "Image") {
        props.source = { uri: "sample.png" };
      }
      children.push(
        name === "Text" ? create(R.Text, props, "Label") : create(R[name], props)
      );
    }
  }
  return create(R.View, {}, ...children);
}

export function cascade(read: (name: string, key: string, id: string) => any): Case[] {
  return styleControls.flatMap((name) =>
    Object.keys(pairs[name]).map((key) => ({
      id: `${name} nested style ${key}`,
      covers: [`${name}Style.${key}`],
      run: () => {
        const values = [0, 1].map((index) =>
          read(name, key, `cascade-${name}-${key}-${index}`)
        );
        if (
          values.some((v) => v == null) ||
          JSON.stringify(values[0]) === JSON.stringify(values[1])
        ) {
          throw Error(`Style did not change: ${name}.${key}`);
        }
        return values;
      }
    }))
  );
}
