// The Intersection Observer and Resize Observer standards. The engine calls `look` a frame
// after something ran that can have changed the layout.
const style = getComputedStyle;
const active = new Set();
const rect = (x, y, width, height) => new DOMRectReadOnly(x, y, width, height);
const pixels = (value) => parseFloat(value) || 0;

/** Sends the records of OBSERVER, which has them in RECORDS, as a task. */
function deliver(observer) {
  if (observer.records.length && !observer.sending) {
    observer.sending = true;
    task(() => {
      observer.sending = false;
      const records = observer.records.splice(0);
      if (records.length) {
        observer.callback.call(observer.self, records, observer.self);
      }
    });
  }
}

function look() {
  for (const observer of active) {
    observer.look(observer);
    deliver(observer);
  }
  return active.size > 0;
}

function needElement(value) {
  if (!(value instanceof Element)) {
    throw new TypeError("parameter 1 is not of type 'Element'.");
  }
}

function needCallback(value) {
  if (typeof value !== "function") {
    throw new TypeError("parameter 1 is not of type 'Function'.");
  }
}

function watch(observer, target, data) {
  observer.targets.set(target, data);
  active.add(observer);
  host("layout", look);
}

function unwatch(observer, target) {
  observer.targets.delete(target);
  observer.records = observer.records.filter((entry) => entry.target !== target);
  if (!observer.targets.size) {
    active.delete(observer);
  }
}

function stop(observer) {
  observer.targets.clear();
  observer.records.length = 0;
  active.delete(observer);
}

// ---- Intersections

function margins(value = "0px") {
  const parts = String(value).trim().split(/\s+/).filter(Boolean);
  const list = parts.map((part) => {
    const match =
      /^([+-]?(?:\d+\.?\d*|\.\d+))(px|%)$/i.exec(part) ?? /^([+-]?0+)()$/.exec(part);
    if (!match) {
      throw new DOMException(
        "A margin must be specified in pixels or percent.",
        "SyntaxError"
      );
    }
    return { value: Number(match[1]), unit: match[2].toLowerCase() || "px" };
  });
  if (list.length > 4) {
    throw new DOMException("A margin has at most four values.", "SyntaxError");
  }
  const [top = { value: 0, unit: "px" }, right = top, bottom = top, left = right] =
    list;
  return [top, right, bottom, left];
}

const marginText = (list) => list.map(({ value, unit }) => value + unit).join(" ");

/** BOX, with left, top, right and bottom, made larger by the margins LIST. */
function grow(box, list) {
  const size = [box.bottom - box.top, box.right - box.left];
  const [top, right, bottom, left] = list.map(({ value, unit }, i) =>
    unit === "%" ? (value * size[i % 2]) / 100 : value
  );
  return {
    left: box.left - left,
    top: box.top - top,
    right: box.right + right,
    bottom: box.bottom + bottom
  };
}

function clip(box, other) {
  const result = {
    left: Math.max(box.left, other.left),
    top: Math.max(box.top, other.top),
    right: Math.min(box.right, other.right),
    bottom: Math.min(box.bottom, other.bottom)
  };
  return result.right >= result.left && result.bottom >= result.top
    ? result
    : undefined;
}

const clips = (css) =>
  [css.overflowX, css.overflowY].some((value) => value !== "visible" && value);

/** The box inside of the borders of ELEMENT. */
function inside(element, css) {
  const box = element.getBoundingClientRect();
  return {
    left: box.left + pixels(css.borderLeftWidth),
    top: box.top + pixels(css.borderTopWidth),
    right: box.right - pixels(css.borderRightWidth),
    bottom: box.bottom - pixels(css.borderBottomWidth)
  };
}

function rootBox({ root, rootMargin }) {
  let box;
  if (root instanceof Element) {
    const css = style(root);
    box = clips(css) ? inside(root, css) : root.getBoundingClientRect();
  } else {
    const { documentElement: page } = document;
    const width = page?.clientWidth || innerWidth;
    box = { left: 0, top: 0, right: width, bottom: innerHeight };
  }
  return grow(box, rootMargin);
}

function visiblePart(observer, target, box, bounds) {
  if (!target.isConnected || !target.getClientRects().length) {
    return undefined;
  }
  const root = observer.root instanceof Element ? observer.root : undefined;
  if (root && (root === target || !root.contains(target))) {
    return undefined;
  }
  let result = box;
  let { position } = style(target);
  for (
    let at = target.parentElement;
    at && at !== root && result;
    at = at.parentElement
  ) {
    const css = style(at);
    const holds =
      position === "fixed"
        ? false
        : position !== "absolute" || css.position !== "static";
    if (holds) {
      if (clips(css) && at !== document.documentElement && at !== document.body) {
        result = clip(result, grow(inside(at, css), observer.scrollMargin));
      }
      ({ position } = css);
    }
  }
  return result && clip(result, bounds);
}

function lookAtIntersections(observer) {
  const bounds = rootBox(observer);
  for (const [target, last] of observer.targets) {
    const box = target.getBoundingClientRect();
    const part = visiblePart(observer, target, box, bounds);
    const area = box.width * box.height;
    const seen = part ? (part.right - part.left) * (part.bottom - part.top) : 0;
    const ratio = area ? Math.min(seen / area, 1) : part ? 1 : 0;
    let index = 0;
    if (part) {
      index = observer.thresholds.findIndex((threshold) => threshold > ratio);
      index = index < 0 ? observer.thresholds.length : index;
    }
    if (last.index !== index || last.part !== Boolean(part)) {
      last.index = index;
      last.part = Boolean(part);
      observer.records.push(
        make(IntersectionObserverEntry, {
          kind: "intersection",
          time: performance.now(),
          target,
          rootBounds: rect(
            bounds.left,
            bounds.top,
            bounds.right - bounds.left,
            bounds.bottom - bounds.top
          ),
          boundingClientRect: rect(box.x, box.y, box.width, box.height),
          intersectionRect: part
            ? rect(part.left, part.top, part.right - part.left, part.bottom - part.top)
            : rect(0, 0, 0, 0),
          isIntersecting: Boolean(part),
          isVisible: false,
          intersectionRatio: ratio
        })
      );
    }
  }
}

class IntersectionObserver {
  constructor(callback, options) {
    needCallback(callback);
    const {
      root = null,
      rootMargin,
      scrollMargin,
      threshold = 0,
      delay = 0
    } = dictionary(options, "parameter 2");
    if (root !== null && !(root instanceof Element) && !(root instanceof Document)) {
      throw new TypeError("The root is not an Element or a Document.");
    }
    const given =
      threshold !== null && typeof threshold === "object"
        ? [...threshold]
        : [threshold];
    const thresholds = given.map((value) => {
      const number = Math.fround(value);
      if (!Number.isFinite(number)) {
        throw new TypeError("The threshold is not finite.");
      }
      if (number < 0 || number > 1) {
        throw new RangeError("Threshold values must be numbers between 0 and 1");
      }
      return number;
    });
    thresholds.sort((a, b) => a - b);
    states.set(this, {
      kind: "intersections",
      self: this,
      callback,
      root,
      rootMargin: margins(rootMargin),
      scrollMargin: margins(scrollMargin),
      thresholds: Object.freeze(thresholds.length ? thresholds : [0]),
      delay: Number(delay) || 0,
      records: [],
      targets: new Map(),
      look: lookAtIntersections
    });
  }
  get root() {
    return own(this, "intersections").root;
  }
  get rootMargin() {
    return marginText(own(this, "intersections").rootMargin);
  }
  get scrollMargin() {
    return marginText(own(this, "intersections").scrollMargin);
  }
  get thresholds() {
    return own(this, "intersections").thresholds;
  }
  get delay() {
    return own(this, "intersections").delay;
  }
  get trackVisibility() {
    return own(this, "intersections") && false;
  }
  observe(target) {
    const observer = own(this, "intersections");
    needElement(target);
    if (!observer.targets.has(target)) {
      watch(observer, target, {});
    }
  }
  unobserve(target) {
    const observer = own(this, "intersections");
    needElement(target);
    unwatch(observer, target);
  }
  disconnect() {
    stop(own(this, "intersections"));
  }
  takeRecords() {
    return own(this, "intersections").records.splice(0);
  }
}

class IntersectionObserverEntry {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
}

/** Gives CLASS a getter for each of NAMES in the hidden state of its objects. */
function parts(Class, kind, ...names) {
  for (const name of names) {
    Object.defineProperty(Class.prototype, name, {
      get() {
        return own(this, kind)[name];
      },
      configurable: true
    });
  }
}
parts(
  IntersectionObserverEntry,
  "intersection",
  "time",
  "rootBounds",
  "boundingClientRect",
  "intersectionRect",
  "isIntersecting",
  "isVisible",
  "intersectionRatio",
  "target"
);

// ---- Sizes

const BOXES = ["border-box", "content-box", "device-pixel-content-box"];

/** The sizes of the boxes of ELEMENT, and the place of its content in the padding. */
function measure(element) {
  if (element instanceof SVGGraphicsElement && !(element instanceof SVGSVGElement)) {
    const { width, height } = element.getBBox();
    return {
      content: [width, height],
      border: [width, height],
      x: 0,
      y: 0,
      vertical: false
    };
  }
  const css = style(element);
  if (!element.isConnected || css.display === "none" || css.display === "inline") {
    return { content: [0, 0], border: [0, 0], x: 0, y: 0, vertical: false };
  }
  const sides = (before, after) =>
    ["Left", "Right", "Top", "Bottom"].map((side) =>
      pixels(css[before + side + after])
    );
  const [pl, pr, pt, pb] = sides("padding", "");
  const [bl, br, bt, bb] = sides("border", "Width");
  const extra = [pl + pr + bl + br, pt + pb + bt + bb];
  const outside = css.boxSizing === "border-box";
  const box = element.getBoundingClientRect();
  const content = [css.width, css.height].map((value, i) => {
    const size = value.endsWith("px")
      ? pixels(value) - (outside ? extra[i] : 0)
      : [box.width, box.height][i] - extra[i];
    return Math.max(0, size);
  });
  return {
    content,
    border: content.map((size, i) => size + extra[i]),
    x: pl,
    y: pt,
    vertical: /^(vertical|sideways)/.test(css.writingMode)
  };
}

const sizeOf = ([width, height], vertical) =>
  Object.freeze([
    make(ResizeObserverSize, {
      kind: "size",
      inlineSize: vertical ? height : width,
      blockSize: vertical ? width : height
    })
  ]);

const boxOf = ({ content, border }, box) =>
  box === "border-box"
    ? border
    : box === "content-box"
      ? content
      : content.map((size) => Math.round(size * devicePixelRatio));

function lookAtSizes(observer) {
  for (const [target, last] of observer.targets) {
    const sizes = measure(target);
    const [width, height] = boxOf(sizes, last.box);
    if (width !== last.width || height !== last.height) {
      last.width = width;
      last.height = height;
      const { content, vertical } = sizes;
      observer.records.push(
        make(ResizeObserverEntry, {
          kind: "resize",
          target,
          contentRect: rect(sizes.x, sizes.y, ...content),
          borderBoxSize: sizeOf(sizes.border, vertical),
          contentBoxSize: sizeOf(content, vertical),
          devicePixelContentBoxSize: sizeOf(boxOf(sizes, BOXES[2]), vertical)
        })
      );
    }
  }
}

class ResizeObserver {
  constructor(callback) {
    needCallback(callback);
    states.set(this, {
      kind: "sizes",
      self: this,
      callback,
      records: [],
      targets: new Map(),
      look: lookAtSizes
    });
  }
  observe(target, options) {
    const observer = own(this, "sizes");
    needElement(target);
    const { box = "content-box" } = dictionary(options, "parameter 2");
    if (!BOXES.includes(String(box))) {
      throw new TypeError(
        `The provided value '${box}' is not a valid enum value of type ResizeObserverBoxOptions.`
      );
    }
    if (observer.targets.get(target)?.box !== String(box)) {
      unwatch(observer, target);
      watch(observer, target, { box: String(box), width: 0, height: 0 });
    }
  }
  unobserve(target) {
    const observer = own(this, "sizes");
    needElement(target);
    unwatch(observer, target);
  }
  disconnect() {
    stop(own(this, "sizes"));
  }
}

class ResizeObserverEntry {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
}
parts(
  ResizeObserverEntry,
  "resize",
  "target",
  "contentRect",
  "contentBoxSize",
  "borderBoxSize",
  "devicePixelContentBoxSize"
);

class ResizeObserverSize {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
}
parts(ResizeObserverSize, "size", "inlineSize", "blockSize");

return web({
  IntersectionObserver,
  IntersectionObserverEntry,
  ResizeObserver,
  ResizeObserverEntry,
  ResizeObserverSize
});
