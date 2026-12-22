import type { Case } from "./case.ts";

/* Every box has a fixed place, so that reference/fabric.cjs can add positions up. */
const at = (left: number, top: number, width: number, height: number) => ({
  position: "absolute" as const,
  left,
  top,
  width,
  height
});
export const places = {
  root: at(20, 10, 300, 200),
  first: { ...at(10, 20, 50, 30), borderWidth: 2, borderColor: "#000000" },
  second: at(70, 20, 60, 25),
  third: at(10, 90, 100, 80),
  inner: at(5, 6, 20, 10)
};

/** The component behind each instance type, with a view of that type as `first`. */
export const types: Record<string, string> = {
  HostInstance: "View",
  ViewInstance: "View",
  TextInstance: "Text",
  ImageInstance: "Image",
  PressableInstance: "Pressable",
  TouchableOpacityInstance: "TouchableOpacity",
  TouchableHighlightInstance: "TouchableHighlight",
  SafeAreaViewInstance: "SafeAreaView"
};

/** The tree of one component: a root with three children and a grandchild. */
export const tree = (create: any, native: any, component: string, refs: any) => {
  const { View, Text } = native;
  const keep = (name: string) => (node: any) => {
    refs[name] = node;
  };
  // A highlight changes its only child and requires one.
  const content = component === "TouchableHighlight" ? [create(View, {})] : [];
  return create(
    View,
    { ref: keep("root"), style: places.root },
    create(
      native[component],
      { ref: keep("first"), nativeID: `first-${component}`, style: places.first },
      ...content
    ),
    create(Text, { ref: keep("second"), style: places.second }, "hi there"),
    create(
      View,
      { ref: keep("third"), style: places.third },
      create(View, { ref: keep("inner"), style: places.inner })
    )
  );
};

/** Member name to a reading of it. Views are named by their place in the tree. */
const readings: Record<string, (refs: any, name: (node: any) => any) => any> = {
  childElementCount: ({ root, first }) => [
    root.childElementCount,
    first.childElementCount
  ],
  childNodes: ({ root }, name) => Array.from(root.childNodes).map(name),
  children: ({ root }, name) => Array.from(root.children).map(name),
  clientHeight: ({ first, second }) => [first.clientHeight, second.clientHeight],
  clientLeft: ({ first, second }) => [first.clientLeft, second.clientLeft],
  clientTop: ({ first, second }) => [first.clientTop, second.clientTop],
  clientWidth: ({ first, second }) => [first.clientWidth, second.clientWidth],
  compareDocumentPosition: ({ root, first, second, inner }) => [
    first.compareDocumentPosition(first),
    first.compareDocumentPosition(second),
    second.compareDocumentPosition(first),
    root.compareDocumentPosition(first),
    first.compareDocumentPosition(root),
    first.compareDocumentPosition(inner)
  ],
  contains: ({ root, first, inner }) => [
    root.contains(first),
    root.contains(inner),
    first.contains(root),
    first.contains(first)
  ],
  firstChild: ({ root }, name) => name(root.firstChild),
  firstElementChild: ({ root }, name) => name(root.firstElementChild),
  getBoundingClientRect: ({ root, first }) => {
    const [outer, rect] = [root, first].map((node) => node.getBoundingClientRect());
    return [
      rect.x - outer.x,
      rect.y - outer.y,
      rect.width,
      rect.height,
      rect.right - rect.left,
      rect.bottom - rect.top
    ];
  },
  getRootNode: ({ first }) => [
    first.getRootNode() === first.ownerDocument,
    first.getRootNode().nodeName
  ],
  hasChildNodes: ({ root, inner }) => [root.hasChildNodes(), inner.hasChildNodes()],
  id: ({ first, second }) => [first.id, second.id],
  isConnected: ({ first }) => first.isConnected,
  lastChild: ({ root }, name) => name(root.lastChild),
  lastElementChild: ({ root }, name) => name(root.lastElementChild),
  measure: ({ first }) => {
    let found: any[] = [];
    first.measure((...values: any[]) => (found = values));
    return found.slice(0, 4);
  },
  measureInWindow: ({ root, first }) => {
    let [outer, found]: any[][] = [[], []];
    root.measureInWindow((...values: any[]) => (outer = values));
    first.measureInWindow((...values: any[]) => (found = values));
    return [found[0] - outer[0], found[1] - outer[1], found[2], found[3]];
  },
  measureLayout: ({ root, first }) => {
    let found: any[] = [];
    first.measureLayout(root, (...values: any[]) => (found = values));
    return found;
  },
  nextElementSibling: ({ first, third }, name) => [
    name(first.nextElementSibling),
    name(third.nextElementSibling)
  ],
  nextSibling: ({ first, third }, name) => [
    name(first.nextSibling),
    name(third.nextSibling)
  ],
  nodeName: ({ first }) => first.nodeName,
  nodeType: ({ first }) => first.nodeType,
  nodeValue: ({ first }) => first.nodeValue,
  offsetHeight: ({ first }) => first.offsetHeight,
  offsetLeft: ({ first, inner }) => [first.offsetLeft, inner.offsetLeft],
  offsetParent: ({ first }, name) => name(first.offsetParent),
  offsetTop: ({ first, inner }) => [first.offsetTop, inner.offsetTop],
  offsetWidth: ({ first }) => first.offsetWidth,
  ownerDocument: ({ first }) => [
    first.ownerDocument.nodeName,
    first.ownerDocument.nodeType
  ],
  parentElement: ({ first, inner }, name) => [
    name(first.parentElement),
    name(inner.parentElement)
  ],
  parentNode: ({ first, inner }, name) => [
    name(first.parentNode),
    name(inner.parentNode)
  ],
  previousElementSibling: ({ first, second }, name) => [
    name(first.previousElementSibling),
    name(second.previousElementSibling)
  ],
  previousSibling: ({ first, second }, name) => [
    name(first.previousSibling),
    name(second.previousSibling)
  ],
  scrollHeight: ({ first }) => first.scrollHeight,
  scrollLeft: ({ first }) => first.scrollLeft,
  scrollTop: ({ first }) => first.scrollTop,
  scrollWidth: ({ first }) => first.scrollWidth,
  tagName: ({ first }) => first.tagName,
  textContent: ({ first, third }) => [first.textContent, third.textContent]
};

/** TREES returns, by component name, the references of one mounted tree. */
export const elements = (trees: () => any): Case[] =>
  Object.entries(types).flatMap(([type, component]) =>
    Object.entries(readings).map(([member, read]) => ({
      id: `${type}.${member}`,
      covers: [`${type}.${member}`],
      run: () => {
        const refs = trees()[component];
        const name = (node: any) =>
          node === null
            ? null
            : (Object.keys(refs).find((key) => refs[key] === node) ?? node.nodeName);
        return read(refs, name);
      }
    }))
  );
