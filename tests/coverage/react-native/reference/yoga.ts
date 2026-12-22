import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import type { Box, Scene } from "../layout.ts";

/* Lay the scenes out with the Yoga sources inside the react-native package. Style
 * names reach Yoga as in ReactCommon/react/renderer/components/view. */
const edge: Record<string, string> = {
  "": "All",
  Inline: "Horizontal",
  InlineStart: "Start",
  InlineEnd: "End",
  Block: "Vertical",
  BlockStart: "Top",
  BlockEnd: "Bottom"
};
const camel = (value: string) =>
  value.replace(/(^|-)(\w)/g, (_, __, letter) => letter.toUpperCase());

function call(name: string, value: any): string {
  const set = (method: string, first = "") => {
    if (value === "auto") {
      return `YGNodeStyleSet${method}Auto(n${first});`;
    }
    const percent = typeof value === "string" && value.endsWith("%");
    const number = percent ? value.slice(0, -1) : value;
    return `YGNodeStyleSet${method}${percent ? "Percent" : ""}(n${first}, ${number});`;
  };
  const spaced = /^(margin|padding)(.*)$/.exec(name);
  if (spaced) {
    const side = edge[spaced[2]!] ?? spaced[2];
    return set(camel(spaced[1]!), `, YGEdge${side}`);
  }
  const border = /^border(.*)Width$/.exec(name);
  if (border) {
    return set("Border", `, YGEdge${edge[border[1]!] ?? border[1]}`);
  }
  if (name.startsWith("inset")) {
    return set("Position", `, YGEdge${edge[name.slice(5)]}`);
  }
  if (["top", "right", "bottom", "left", "start", "end"].includes(name)) {
    return set("Position", `, YGEdge${camel(name)}`);
  }
  const gutter = { gap: "All", rowGap: "Row", columnGap: "Column" }[name];
  if (gutter) {
    return set("Gap", `, YGGutter${gutter}`);
  }
  const [method, type] = {
    alignContent: ["AlignContent", "Align"],
    alignItems: ["AlignItems", "Align"],
    alignSelf: ["AlignSelf", "Align"],
    boxSizing: ["BoxSizing", "BoxSizing"],
    direction: ["Direction", "Direction"],
    display: ["Display", "Display"],
    flexDirection: ["FlexDirection", "FlexDirection"],
    flexWrap: ["FlexWrap", "Wrap"],
    justifyContent: ["JustifyContent", "Justify"],
    position: ["PositionType", "PositionType"]
  }[name] ?? [camel(name)];
  if (!type) {
    return set(method!);
  }
  const choice =
    type === "Direction"
      ? value.toUpperCase()
      : type === "Wrap" && value === "nowrap"
        ? "NoWrap"
        : camel(value);
  return `YGNodeStyleSet${method}(n, YG${type}${choice});`;
}

const node = (box: Box): string =>
  `[&] { auto n = YGNodeNewWithConfig(config); ${Object.entries(box.style)
    .map(([name, value]) => call(name, value))
    .join(" ")} ${(box.children ?? [])
    .map((child, index) => `YGNodeInsertChild(n, ${node(child)}, ${index});`)
    .join(" ")} return n; }()`;

export function yoga(scenes: Scene[], reactNative: string, scratch: string) {
  const source = path.join(reactNative, "ReactCommon/yoga");
  const files = fs
    .readdirSync(source, { recursive: true, encoding: "utf8" })
    .filter((file) => file.endsWith(".cpp"))
    .map((file) => path.join(source, file));
  const program = path.join(scratch, "layout.cpp");
  fs.writeFileSync(
    program,
    `#include <yoga/Yoga.h>
#include <cstdio>
static bool first;
static void show(YGNodeRef n, float x, float y) {
  printf("%s[%g,%g,%g,%g]", first ? "" : ",", x, y, YGNodeLayoutGetWidth(n), YGNodeLayoutGetHeight(n));
  first = false;
  for (size_t i = 0; i < YGNodeGetChildCount(n); i++) {
    auto child = YGNodeGetChild(n, i);
    show(child, x + YGNodeLayoutGetLeft(child), y + YGNodeLayoutGetTop(child));
  }
}
static void scene(YGNodeRef n) {
  YGNodeCalculateLayout(n, YGUndefined, YGUndefined, YGDirectionLTR);
  first = true;
  printf("[");
  show(n, 0, 0);
  printf("]\\n");
}
int main() {
  auto config = YGConfigNew();
  YGConfigSetErrata(config, YGErrataAll);
${scenes.map((scene) => `  scene(${node(scene.root)});`).join("\n")}
}
`
  );
  const binary = path.join(scratch, "layout");
  const flags = ["-std=c++20", "-O0", "-I", source, "-o", binary];
  execFileSync("g++", [...flags, program, ...files], { stdio: "inherit" });
  const rows = execFileSync(binary, { encoding: "utf8" }).trim().split("\n");
  return scenes.map((scene, index) => [scene.id, rows[index]!] as const);
}
