/* The native side of React Native's renderer: a shadow tree of boxes. The fixtures use
 * fixed absolute boxes and a single centered child in a column. reference/yoga.ts answers for layout itself. */
const roots = new Map();
let dispatch = null;
const number = (value) => (typeof value === "number" ? value : 0);

const make = (family, props, children) => ({ family, props, children });
const attach = (node, parent) => {
  node.family.node = node;
  node.family.parent = parent;
  for (const child of node.children) {
    attach(child, node.family);
  }
};
const current = (node) => node.family.node ?? node;
const connected = (node) => {
  let at = node.family;
  while (at.parent) {
    at = at.parent;
  }
  return at.root === true && roots.get(at.tag) === at;
};
const border = (props) =>
  ["Top", "Right", "Bottom", "Left"].map((side) =>
    number(props[`border${side}Width`] ?? props.borderWidth)
  );
const rect = (node) => {
  const { props, family } = current(node);
  if (family.root) {
    return [0, 0, 400, 800];
  }
  if (family.name === "ModalHostView") {
    // ModalHostViewComponentDescriptor.h gives it the size of the window.
    return [0, 0, ...module.exports.window];
  }
  const parent = family.parent.node;
  const [x, y, width, height] = rect(parent);
  const [top, right, bottom, left] = border(parent.props);
  const single = parent.children.length === 1 && props.position !== "absolute";
  const dx =
    single && parent.props.alignItems === "center"
      ? (width - left - right - number(props.width)) / 2
      : 0;
  const dy =
    single && parent.props.justifyContent === "center"
      ? (height - top - bottom - number(props.height)) / 2
      : 0;
  return [
    x + left + dx + number(props.left),
    y + top + dy + number(props.top),
    number(props.width),
    number(props.height)
  ];
};
const path = (node) => {
  const found = [];
  for (let at = node.family; at; at = at.parent) {
    found.unshift(at);
  }
  return found;
};
// The bits of Node.compareDocumentPosition.
const compare = (node, other) => {
  const [a, b] = [path(node), path(other)];
  if (a[0] !== b[0]) {
    return 1;
  }
  let depth = 0;
  while (a[depth] && a[depth] === b[depth]) {
    depth++;
  }
  if (depth === a.length) {
    return depth === b.length ? 0 : 20;
  }
  if (depth === b.length) {
    return 10;
  }
  const order = a[depth - 1].node.children.map((child) => child.family);
  return order.indexOf(a[depth]) < order.indexOf(b[depth]) ? 4 : 2;
};
const text = (node) =>
  node.family.name === "RCTRawText"
    ? node.props.text
    : current(node).children.map(text).join("");
const inside = (node) => {
  const [top, right, bottom, left] = border(current(node).props);
  const [, , width, height] = rect(node);
  return [width - left - right, height - top - bottom];
};
const captured = new Map();
/* Where the contents of a scroll view stand. Android keeps them between both ends, and
 * each of its two scroll views moves along its own axis. */
const scrolled = new Map();
const scroll = (node, to) => {
  const { family } = current(node);
  const across = family.name === "AndroidHorizontalScrollView" ? 0 : 1;
  const contents = family.node.children.find((child) => child.children.length);
  const [, , ...size] = contents ? rect(contents) : [0, 0, 0, 0];
  const most = Math.max(0, size[across] - inside(node)[across]);
  const place = [0, 0];
  place[across] = Math.min(most, Math.max(0, to[across] ?? most));
  scrolled.set(family, place);
  lookAround(family);
  if (inPage(family)) {
    tellScroll(family, place);
  }
};
/* The page of methods.ts hears of its places and of its scrolling. Other cases tell of
 * them by hand. */
const page = 90001;
const inPage = (family) => {
  let at = family;
  while (at.parent) {
    at = at.parent;
  }
  return at.tag === page;
};
const places = new Map();
const tellPlaces = (node) => {
  for (const child of node.children) {
    tellPlaces(child);
  }
  if (!node.props.onLayout) {
    return;
  }
  const { family } = node;
  const [x, y, width, height] = rect(node);
  const [left, top] = rect(family.parent.node);
  const layout = { x: x - left, y: y - top, width, height };
  if (places.get(family) !== JSON.stringify(layout)) {
    places.set(family, JSON.stringify(layout));
    module.exports.send(family, "topLayout", { target: family.tag, layout });
  }
};
const tellScroll = (family, [x, y]) => {
  const contents = family.node.children.find((child) => child.children.length);
  const [, , width, height] = contents ? rect(contents) : [0, 0, 0, 0];
  const [own, high] = inside(family.node);
  module.exports.send(family, "topScroll", {
    target: family.tag,
    contentInset: { top: 0, bottom: 0, left: 0, right: 0 },
    responderIgnoreScroll: true,
    contentOffset: { x, y },
    contentSize: { width, height },
    layoutMeasurement: { width: own, height: high }
  });
};
/* What Android's scroll view tells the virtual views in it: whether they are in sight,
 * within five of its sizes, or further away. */
const modes = new Map();
const lookAround = (family) => {
  const [x, y, width, height] = rect(family.node);
  const [left, top] = scrolled.get(family) ?? [0, 0];
  const across = family.name === "AndroidHorizontalScrollView";
  const [dx, dy] = across ? [width * 5, 0] : [0, height * 5];
  const box = (x, y, width, height) => ({ x, y, width, height });
  const seen = box(left, top, width, height);
  const near = box(left - dx, top - dy, width + 2 * dx, height + 2 * dy);
  const meet = (a, b) =>
    a.x < b.x + b.width &&
    b.x < a.x + a.width &&
    a.y < b.y + b.height &&
    b.y < a.y + a.height;
  for (const node of everything(family.node)) {
    if (!/^VirtualView/.test(node.family.name)) {
      continue;
    }
    const [a, b, ...size] = rect(node);
    const targetRect = box(a - x, b - y, ...size);
    const mode = meet(targetRect, seen) ? 0 : meet(targetRect, near) ? 1 : 2;
    const before = modes.get(node.family);
    modes.set(node.family, mode);
    // As ReactVirtualView.onModeChange.
    const drawn = node.props.renderState === 1;
    if (mode === before || (mode === 1 && before === 0)) {
      continue;
    }
    if (mode === 0 && before === 1 && drawn) {
      continue;
    }
    const thresholdRect = [seen, near, box(0, 0, 0, 0)][mode];
    module.exports.send(node.family, "topModeChange", { mode, targetRect, thresholdRect });
  }
};
const commands = {
  scrollTo: (node, [x, y]) => scroll(node, [x, y]),
  scrollToEnd: (node) => scroll(node, [])
};
// The component names in ReactCommon/react/renderer that differ from the
// JavaScript ones, as dom::getTagName reports them.
const names = {
  RCTText: "Paragraph",
  RCTVirtualText: "Text",
  RCTImageView: "Image",
  AndroidTextInput: "TextInput",
  AndroidSwitch: "Switch",
  AndroidHorizontalScrollView: "ScrollView",
  AndroidProgressBar: "AndroidProgressBar"
};

const everything = (node) => [node, ...node.children.flatMap(everything)];
const manager = {
  findShadowNodeByTag_DEPRECATED: (tag) =>
    [...roots.values()]
      .flatMap((family) => everything(family.node))
      .find((node) => node.family.tag === tag) ?? null,
  createNode: (tag, name, root, props, handle) =>
    make({ tag, name, handle }, { ...props }, []),
  cloneNode: (node) => make(node.family, node.props, node.children),
  cloneNodeWithNewChildren: (node, children = []) =>
    make(node.family, node.props, [...children]),
  cloneNodeWithNewProps: (node, props) =>
    make(node.family, { ...node.props, ...props }, node.children),
  cloneNodeWithNewChildrenAndProps: (node, children, props) =>
    Array.isArray(children)
      ? make(node.family, { ...node.props, ...props }, [...children])
      : make(node.family, { ...node.props, ...children }, []),
  createChildSet: () => [],
  appendChild: (parent, child) => {
    parent.children.push(child);
    return parent;
  },
  appendChildToSet: (set, child) => {
    set.push(child);
  },
  completeRoot(tag, children) {
    const family = roots.get(tag) ?? { tag, name: "RootView", root: true };
    for (const child of family.node?.children ?? []) {
      child.family.parent = null;
    }
    roots.set(tag, family);
    attach(make(family, {}, children), null);
    if (tag === page) {
      setTimeout(() => tellPlaces(family.node), 0);
    }
    for (const node of everything(family.node)) {
      if (/ScrollView$/.test(node.family.name) && rect(node)[2] && rect(node)[3]) {
        setTimeout(() => connected(node) && lookAround(node.family), 0);
      }
    }
  },
  registerEventHandler(handler) {
    dispatch = handler;
  },
  measure(node, done) {
    const [pageX, pageY, width, height] = rect(node);
    // The place in its parent, which is the start for a dialog.
    const [x, y] =
      node.family.name === "ModalHostView"
        ? [0, 0]
        : module.exports.offset(node).slice(1).reverse();
    done(x, y, width, height, pageX, pageY);
  },
  measureInWindow: (node, done) => done(...rect(node)),
  setIsJSResponder(node, responds, blocks) {
    globalThis.nativeBlocked = responds && blocks;
  },
  measureLayout(node, other, fail, done) {
    const [x, y, width, height] = rect(node);
    const [left, top] = rect(other);
    done(x - left, y - top, width, height);
  },
  dispatchCommand(node, name, args) {
    // React Native keeps this function, so whoever listens has to do it here.
    globalThis.commandSent?.(name, args);
    commands[name]?.(node, args);
  },
  findNodeAtPoint(node, x, y, done) {
    // The point counts from the parent. The last child that holds it lies on top.
    const [left, top] = rect(current(node).family.parent.node);
    let found = null;
    let next = [current(node)];
    while (next.length) {
      const here = next.pop();
      const [a, b, width, height] = rect(here);
      if (
        left + x >= a &&
        top + y >= b &&
        left + x < a + width &&
        top + y < b + height
      ) {
        found = here;
        next = [...here.children];
      }
    }
    done(found?.family.handle ?? null);
  },
  sendAccessibilityEvent(node, name) {
    globalThis.phoneServices.AccessibilityInfo.sendAccessibilityEvent?.(
      node.props.nativeID,
      name
    );
  },
  setNativeProps(node, props) {
    const at = current(node);
    at.props = { ...at.props, ...props };
  },
  compareDocumentPosition: compare,
  getBoundingClientRect: rect,
  unstable_DefaultEventPriority: 32,
  unstable_DiscreteEventPriority: 2,
  unstable_ContinuousEventPriority: 8,
  unstable_IdleEventPriority: 268435456,
  unstable_getCurrentEventPriority: () => 32
};

const handle = (family) => (family?.root ? family.tag : family?.handle);
const offset = (node) => {
  const { family } = current(node);
  const [x, y] = rect(node);
  const [left, top] = rect(family.parent.node);
  const [above, , , before] = border(family.parent.node.props);
  return [
    family.parent.root ? null : handle(family.parent),
    y - top - above,
    x - left - before
  ];
};
const dom = {
  compareDocumentPosition: compare,
  getChildNodes: (node) =>
    current(typeof node === "number" ? roots.get(node).node : node).children.map(
      (child) => child.family.handle
    ),
  getParentNode: (node) =>
    typeof node === "number" ? null : handle(current(node).family.parent),
  isConnected: connected,
  getBorderWidth: (node) => border(current(node).props),
  getBoundingClientRect: rect,
  getInnerSize: inside,
  getScrollPosition: (node) => scrolled.get(current(node).family) ?? [0, 0],
  getScrollSize: inside,
  getTagName: (node) => `RN:${names[node.family.name] ?? node.family.name.replace(/^RCT/, "")}`,
  getTextContent: text,
  hasPointerCapture: (node, id) => captured.get(id) === node.family,
  setPointerCapture: (node, id) => captured.set(id, node.family),
  releasePointerCapture: (node, id) => captured.delete(id),
  getOffset: offset,
  measure: manager.measure,
  measureInWindow: manager.measureInWindow,
  measureLayout: manager.measureLayout,
  setNativeProps: manager.setNativeProps
};

module.exports = {
  manager: new Proxy(manager, {
    get: (known, key) => known[key] ?? (() => undefined)
  }),
  dom,
  offset,
  /** Send a native event to the view behind a public instance. */
  send: (family, type, payload) => dispatch(family.handle, type, payload),
  roots
};
