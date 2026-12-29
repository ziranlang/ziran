import { styleTag, styledTree } from "./style-cascade.ts";

// Read the final declarations emitted by the mounted native component. Both
// physical edges must agree when one shorthand becomes two declarations.
const aliases: Record<string, string[]> = {
  paddingHorizontal: ["padding-left", "padding-right"],
  paddingInline: ["padding-left", "padding-right"],
  paddingVertical: ["padding-top", "padding-bottom"],
  paddingBlock: ["padding-top", "padding-bottom"],
  paddingBlockStart: ["padding-top"],
  paddingBlockEnd: ["padding-bottom"],
  paddingStart: ["padding-inline-start"],
  paddingEnd: ["padding-inline-end"],
  borderStartWidth: ["border-inline-start-width"],
  borderEndWidth: ["border-inline-end-width"],
  borderStartColor: ["border-inline-start-color"],
  borderEndColor: ["border-inline-end-color"],
  borderBlockColor: ["border-top-color", "border-bottom-color"],
  borderBlockStartColor: ["border-top-color"],
  borderBlockEndColor: ["border-bottom-color"],
  borderTopStartRadius: ["border-start-start-radius"],
  borderTopEndRadius: ["border-start-end-radius"],
  borderBottomStartRadius: ["border-end-start-radius"],
  borderBottomEndRadius: ["border-end-end-radius"]
};

function readStyle(props: any, key: string) {
  if (key === "pointerEvents") {
    return props.className
      .split(" ")
      .find((name: string) => name.startsWith("rn-box-"))
      ?.slice(3);
  }
  const declarations: Record<string, string> = {};
  for (const pair of props.style.split(";")) {
    const split = pair.indexOf(":");
    if (split > 0) {
      declarations[pair.slice(0, split).trim()] = pair.slice(split + 1).trim();
    }
  }
  const keys = aliases[key] ?? [
    key.replace(/[A-Z]/g, (ch: string) => "-" + ch.toLowerCase())
  ];
  const value = declarations[keys[0]];
  if (!value || keys.some((k) => declarations[k] !== value)) {
    throw Error(`Missing ${key}: ${props.style}`);
  }
  if (key === "color" || key.endsWith("Color")) {
    if (!/^#[a-f0-9]{6}$/i.test(value)) {
      throw Error(`Unexpected color ${value}`);
    }
    return parseInt("ff" + value.slice(1), 16);
  }
  if (key === "opacity" || key === "zIndex") {
    return Number(value);
  }
  if (value.endsWith("px")) {
    return Number(value.slice(0, -2));
  }
  return value;
}

export function cascadeHost(R: any, create: any, render: any) {
  const hosts: Record<string, any> = {};
  const collect = (node: any): void => {
    if (typeof node === "function") {
      return collect(node());
    }
    if (Array.isArray(node)) {
      for (const child of node) {
        collect(child);
      }
      return;
    }
    if (!node || typeof node !== "object") {
      return;
    }
    if (node.props?.id) {
      hosts[node.props.id] = node.props;
    }
    collect(node.children);
  };
  let mounted = "";
  return (name: string, key: string, id: string) => {
    if (mounted !== name) {
      const rootTag = styleTag(name),
        registry = R.AppRegistry,
        app = `cascade-${name}`;
      registry.registerComponent(app, () => () => styledTree(R, create, name));
      registry.runApplication(app, { rootTag });
      try {
        collect(render(rootTag));
      } finally {
        registry.unmountApplicationComponentAtRootTag(rootTag);
      }
      mounted = name;
    }
    if (!hosts[id]) {
      throw Error(`Missing ${id}`);
    }
    return readStyle(hosts[id], key);
  };
}
