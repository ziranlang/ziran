import type { Probe } from "../components/run.ts";

// The nested component tags in these examples also come from the material
// entry. Only the named feature earns coverage for a compound example.
export function view(
  feature: string,
  id: string,
  markup: string,
  read: Probe["read"],
  expected: string | string[],
  options: Partial<
    Pick<Probe, "selector" | "ready" | "detached" | "steps" | "imports">
  > & {
    setup?: string;
  } = {}
): Probe {
  const { setup = "", ...rest } = options;
  const materialImports = [...markup.matchAll(/<([A-Z]\w*)\b/g)].map(
    (match) => match[1]
  );
  if (!materialImports.includes(feature)) {
    throw Error(`Missing ${feature} in ${id}`);
  }
  return {
    id,
    feature,
    materialImports,
    source: `function App(){ ${setup}\n return (${markup}); }`,
    read,
    expected: typeof expected === "string" ? [expected] : expected,
    ...rest
  };
}

export const tag: Probe["read"] = (node) =>
  node.tagName + "/" + node.textContent?.trim();
export const spacing: Probe["read"] = (node) => {
  const style = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
  return [
    style.paddingTop,
    style.paddingRight,
    style.paddingBottom,
    style.paddingLeft
  ].join("/");
};
export const layout: Probe["read"] = (node) => {
  const style = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
  return [
    style.display,
    style.flexDirection,
    style.alignItems,
    style.justifyContent
  ].join("/");
};
export const pressable: Probe["read"] = (node) =>
  [
    node.tagName,
    node.getAttribute("type"),
    node.matches(":disabled"),
    node.textContent?.trim()
  ].join("/");
export const checked: Probe["read"] = (node) => {
  const input = node.querySelector("input")!;
  return [input.type, input.checked, input.disabled].join("/");
};
