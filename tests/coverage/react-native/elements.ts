import { textNodes } from "./text-nodes.ts";
import { wait, type Case } from "./case.ts";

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
  SwitchInstance: "Switch",
  ActivityIndicatorInstance: "ActivityIndicator",
  ProgressBarAndroidInstance: "ProgressBarAndroid",
  TextInputInstance: "TextInput",
  ScrollViewInstance: "ScrollView",
  ViewInstance: "View",
  TextInstance: "Text",
  ImageInstance: "Image",
  PressableInstance: "Pressable",
  TouchableOpacityInstance: "TouchableOpacity",
  TouchableHighlightInstance: "TouchableHighlight",
  SafeAreaViewInstance: "SafeAreaView"
};

export const components = [
  ...new Set(Object.values(types)),
  "ImageBackground",
  "DrawerLayoutAndroid"
];

/** The tree of one component: a root with three children and a grandchild. */
export const tree = (create: any, native: any, component: string, refs: any) => {
  const { View, Text } = native;
  const keep = (name: string) => (node: any) => {
    refs[name] = node;
  };
  if (component === "ImageBackground") {
    const source = { uri: "photo.png", width: 43, height: 27 };
    const size = { width: 65, height: 39 };
    const style = { position: "absolute", top: 10, left: 10 };
    return create(
      View,
      { ref: keep("root"), style: places.root },
      create(
        native.ImageBackground,
        {
          imageRef: keep("picture"),
          nativeID: "layer",
          style: at(4, 8, 140, 90),
          imageStyle: at(7, 9, 80, 49)
        },
        create(View, { ref: keep("caption"), style: places.inner })
      ),
      create(native.Image, { ref: keep("explicit"), style, ...size }),
      create(native.Image, { ref: keep("sourced"), style, ...size, source }),
      create(native.Image, {
        ref: keep("override"),
        style,
        ...size,
        source,
        src: "override.png"
      })
    );
  }
  // A highlight changes its only child and requires one.
  const content = component === "TouchableHighlight" ? [create(View, {})] : [];
  return create(
    View,
    { ref: keep("root"), style: places.root },
    create(
      native[component],
      {
        ...(component === "ScrollView" ? { innerViewRef: keep("content") } : {}),
        ...(component === "DrawerLayoutAndroid"
          ? { renderNavigationView: () => create(View, {}) }
          : {}),
        ref: keep("first"),
        nativeID: `first-${component}`,
        style: places.first
      },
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
export const readings: Record<string, (refs: any, name: (node: any) => any) => any> = {
  pointerCapture: ({ first, second }) => {
    const state = () => [
      first.hasPointerCapture(7),
      second.hasPointerCapture(7),
      first.hasPointerCapture(8)
    ];
    const before = state();
    first.setPointerCapture(7);
    const held = state();
    first.releasePointerCapture(7);
    return [before, held, state()];
  },
  childElementCount: ({ root, first }) => [
    root.childElementCount,
    first.childElementCount
  ],
  childNodes: ({ root, first }, name) =>
    [root, first].map((node) => Array.from(node.childNodes).map(name)),
  children: ({ root, first }, name) =>
    [root, first].map((node) => Array.from(node.children).map(name)),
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
  firstChild: ({ root, first }, name) => [
    name(root.firstChild),
    name(first.firstChild)
  ],
  firstElementChild: ({ root, first }, name) => [
    name(root.firstElementChild),
    name(first.firstElementChild)
  ],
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
  hasChildNodes: ({ root, first }) => [root.hasChildNodes(), first.hasChildNodes()],
  id: ({ first, second }) => [first.id, second.id],
  isConnected: ({ first }) => first.isConnected,
  lastChild: ({ root, first }, name) => [name(root.lastChild), name(first.lastChild)],
  lastElementChild: ({ root, first }, name) => [
    name(root.lastElementChild),
    name(first.lastElementChild)
  ],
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

/** Names a view by its place in the tree, or by its kind. */
export const namer = (refs: any) => (node: any) =>
  node === null
    ? null
    : (Object.keys(refs).find((key) => key !== "content" && refs[key] === node) ??
      node.nodeName);

function coverage(type: string, component: string, member: string) {
  if (member === "pointerCapture") {
    return ["setPointerCapture", "hasPointerCapture", "releasePointerCapture"].map(
      (method) => `${type}.${method}`
    );
  }
  const features = [`${type}.${member}`];
  // The callback ref must resolve to the mounted host, with the supplied ID and
  // absolute bounds. SafeAreaView inherits ViewProps, already tested by View.
  if (type !== "HostInstance" && component !== "SafeAreaView") {
    if (member === "id") {
      features.push(`${component}Props.nativeID`);
    }
    if (member === "getBoundingClientRect") {
      features.push(`${component}Props.style`);
    }
  }
  return features;
}

/** TREES returns, by component name, the references of one mounted tree. */
export const elements = (trees: () => any, native: any): Case[] => [
  ...Object.entries(types).flatMap(([type, component]) =>
    Object.entries(readings).map(([member, read]) => ({
      id: `${type}.${member}`,
      covers: coverage(type, component, member),
      run: () => {
        const refs = trees()[component];
        return read(refs, namer(refs));
      }
    }))
  ),
  ...textNodes(trees),
  ...Object.entries(types).map(([type, component]) => ({
    // Two calls add up, and what they don't name keeps its value. The view then goes back
    // to its place, because several types share one view.
    id: `${type}.setNativeProps`,
    covers: [`${type}.setNativeProps`],
    run: async () => {
      const { first } = trees()[component];
      const place = () => [
        first.offsetLeft,
        first.offsetTop,
        first.offsetWidth,
        first.offsetHeight
      ];
      const steps = [place()];
      const { left, top, width, height } = places.first;
      // The reference of an activity indicator is the spinner in the middle of its box.
      const styles =
        component === "ActivityIndicator"
          ? [{ width: 16 }, { height: 12 }, { width: 20, height: 20 }]
          : [
              { left: 14, width: 77 },
              { top: 31, height: 41 },
              { left, top, width, height }
            ];
      for (const style of styles) {
        first.setNativeProps({ style });
        await wait(60);
        steps.push(place());
      }
      if (new Set(steps.map((step) => step.join())).size !== 3) {
        throw Error(`The view did not move: ${JSON.stringify(steps)}`);
      }
      return steps;
    }
  })),
  ...["measure", "measureInWindow", "measureLayout"].map((member) => ({
    id: `DrawerLayoutAndroidInstance.${member}`,
    covers: ["", "Instance", "Props"].map(
      (end) => `DrawerLayoutAndroid${end}.${end === "Props" ? "style" : member}`
    ),
    run: () => readings[member](trees().DrawerLayoutAndroid, () => null)
  })),
  {
    id: "DrawerLayoutAndroidInstance.setNativeProps",
    covers: ["", "Instance"].map((end) => `DrawerLayoutAndroid${end}.setNativeProps`),
    run: async () => {
      const refs = trees().DrawerLayoutAndroid,
        steps: any[] = [];
      const { left, width } = places.first;
      for (const style of [
        { left: 14, width: 77 },
        { left, width }
      ]) {
        refs.first.setNativeProps({ style });
        await wait(60);
        steps.push(readings.measureLayout(refs, () => null));
      }
      return steps;
    }
  },
  {
    id: "ImageBackground.picture and caption",
    covers: [
      "ImageBackgroundProps.imageRef",
      "ImageBackgroundProps.nativeID",
      "ImageBackgroundProps.style",
      "ImageBackgroundProps.imageStyle",
      "ImageBackgroundProps.children"
    ],
    run: () => {
      const { picture, caption, root } = trees().ImageBackground;
      const box = root.firstElementChild;
      return [
        picture.nodeName,
        picture.id,
        picture.isConnected,
        box.firstElementChild === picture,
        picture.nextSibling === caption,
        caption.parentElement === box,
        box.offsetWidth,
        box.offsetHeight,
        picture.offsetLeft,
        picture.offsetTop,
        picture.offsetWidth,
        picture.offsetHeight
      ];
    }
  },
  {
    id: "Image.source dimension precedence",
    covers: [
      "ImageProps.width",
      "ImageProps.height",
      "ImageProps.source",
      "ImageProps.src",
      "ImageURISource.width",
      "ImageURISource.height"
    ],
    run: () => {
      const { explicit, sourced, override } = trees().ImageBackground;
      return [explicit, sourced, override].map((node) => [
        node.offsetWidth,
        node.offsetHeight
      ]);
    }
  },
  {
    id: "TextInputInstance.getNativeRef",
    covers: ["TextInputInstance.getNativeRef"],
    run: () => {
      const { first } = trees().TextInput;
      return first.getNativeRef() === first;
    }
  },
  {
    id: "ScrollViewInstance.getNativeScrollRef",
    covers: ["ScrollViewInstance.getNativeScrollRef"],
    run: () => {
      const { first } = trees().ScrollView;
      return first.getNativeScrollRef() === first;
    }
  },
  {
    id: "ScrollViewInstance.content and responder",
    covers: [
      "ScrollViewProps.innerViewRef",
      ...[
        "ScrollViewInstance",
        "ScrollViewImperativeMethods",
        "ScrollResponderType"
      ].flatMap((type) =>
        [
          "getScrollResponder",
          "getScrollableNode",
          "getInnerViewNode",
          "getInnerViewRef",
          "getNativeScrollRef"
        ].map((method) => `${type}.${method}`)
      )
    ],
    run: () => {
      const { first, content } = trees().ScrollView;
      const responder = first.getScrollResponder();
      const outer = native.findNodeHandle(first),
        inner = native.findNodeHandle(content);
      return [
        first !== responder,
        typeof outer === "number",
        typeof inner === "number",
        outer !== inner,
        content.nodeName,
        content === first.firstElementChild,
        content.parentElement === first,
        ...[first, responder].map((view) => [
          view.getNativeScrollRef() === first,
          view.getScrollResponder() === responder,
          view.getInnerViewRef() === content,
          view.getInnerViewNode() === inner,
          view.getScrollableNode() === outer
        ])
      ];
    }
  },
  {
    id: "TextInputInstance.focus cycle",
    covers: [
      "TextInputInstance.focus",
      "TextInputInstance.isFocused",
      "TextInputInstance.blur"
    ],
    run: () => {
      const { first } = trees().TextInput;
      const before = first.isFocused();
      first.focus();
      const focused = first.isFocused();
      first.blur();
      return [before, focused, first.isFocused()];
    }
  }
];
