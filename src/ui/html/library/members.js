// Members of the engine's own classes, see dom_members.h: references to other elements, and what
// the performance object counts.
const REFERENCES = {
  ariaActiveDescendantElement: "aria-activedescendant",
  ariaControlsElements: "aria-controls",
  ariaDescribedByElements: "aria-describedby",
  ariaDetailsElements: "aria-details",
  ariaErrorMessageElements: "aria-errormessage",
  ariaFlowToElements: "aria-flowto",
  ariaLabelledByElements: "aria-labelledby",
  ariaOwnsElements: "aria-owns"
};
/** The elements that a program has set, by element and attribute, and the last answers. */
const given = new WeakMap();
const answers = new WeakMap();

function part(map, element) {
  let parts = map.get(element);
  if (!parts) {
    parts = {};
    map.set(element, parts);
  }
  return parts;
}

/** Whether TARGET is in the tree of ELEMENT or in one around it. */
function reaches(element, target) {
  const root = target.getRootNode();
  for (let at = element.getRootNode(); at; at = at.host?.getRootNode()) {
    if (at === root) {
      return true;
    }
  }
  return false;
}

function referenced(element, attribute) {
  const text = element.getAttribute(attribute);
  if (text === null) {
    return null;
  }
  const set = part(given, element)[attribute];
  if (set && text === "") {
    return set
      .map((item) => item.deref())
      .filter((item) => item && reaches(element, item));
  }
  const root = element.getRootNode();
  return text
    .split(/[\t\n\f\r ]+/)
    .filter(Boolean)
    .map((id) => root.getElementById?.(id))
    .filter(Boolean);
}

function setReferences(element, attribute, elements) {
  const parts = part(given, element);
  if (elements === null) {
    delete parts[attribute];
    element.removeAttribute(attribute);
    return;
  }
  for (const item of elements) {
    if (!(item instanceof Element)) {
      throw new TypeError("Failed to convert value to 'Element'.");
    }
  }
  element.setAttribute(attribute, "");
  parts[attribute] = elements.map((item) => new WeakRef(item));
}

const _members = {
  mediaKeys: (element) => host("media", element, "mediaKeys") ?? null,
  setMediaKeys: (element, ...rest) =>
    host("library", "_setMediaKeys")(element, rest[0], rest.length),
  webkitMatchesSelector: (element, ...rest) =>
    Element.prototype.matches.apply(element, rest),
  webkitEntries: (input) => {
    void input.files;
    return [];
  },
  overallProgress(animation) {
    const { currentTime, effect } = animation;
    if (!effect || currentTime === null) {
      return null;
    }
    const { endTime } = effect.getComputedTiming();
    if (endTime === Infinity) {
      return 0;
    }
    const share = endTime ? currentTime / endTime : currentTime < 0 ? 0 : 1;
    return Math.min(1, Math.max(0, share));
  },
  duration: (timeline) =>
    timeline instanceof ScrollTimeline ? CSS.percent(100) : null,
  eventCounts: () => (counts ??= make(EventCounts, { kind: "counts" })),
  interactionCount: () => host("event counts").interactions
};
for (const [name, attribute] of Object.entries(REFERENCES)) {
  const single = name.endsWith("Element");
  _members[name] = (element) => {
    const found = referenced(element, attribute);
    if (single) {
      return found?.[0] ?? null;
    }
    const known = part(answers, element);
    const old = known[attribute];
    if (
      !found ||
      !old ||
      old.length !== found.length ||
      old.some((item, i) => item !== found[i])
    ) {
      known[attribute] = found && Object.freeze(found);
    }
    return known[attribute];
  };
  _members["set " + name] = (element, value) => {
    const none = value === null || value === undefined;
    setReferences(element, attribute, none ? null : single ? [value] : [...value]);
  };
}

let counts;

/** How often each kind of event of the user has reached the page. */
class EventCounts {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get size() {
    return entries(this).length;
  }
  has(type) {
    return entries(this).some(([name]) => name === `${type}`);
  }
  get(type) {
    return entries(this).find(([name]) => name === `${type}`)?.[1];
  }
  forEach(action, receiver) {
    if (typeof action !== "function") {
      throw new TypeError("parameter 1 is not of type 'Function'.");
    }
    for (const [name, count] of entries(this)) {
      action.call(receiver, count, name, this);
    }
  }
  entries() {
    return entries(this).values();
  }
  keys() {
    return entries(this)
      .map(([name]) => name)
      .values();
  }
  values() {
    return entries(this)
      .map(([, count]) => count)
      .values();
  }
  [Symbol.iterator]() {
    return this.entries();
  }
}

function entries(object) {
  own(object, "counts");
  return host("event counts").counts;
}

return web({
  EventCounts,
  _members
});
