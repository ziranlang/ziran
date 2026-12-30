import { controls, eventControl } from "./events.ts";

// AppRegistry returns a deferred root. Resolve it exactly once, retaining the
// mounted element through focus, blur and click, then release the surface.
export const resolve = (node: any, id: string): any => {
  if (typeof node === "function") {
    return resolve(node(), id);
  }
  if (!node || typeof node !== "object") {
    return null;
  }
  if (node.props?.id === id) {
    return node.props;
  }
  const children = Array.isArray(node) ? node : [node.children];
  for (const child of children) {
    const found = resolve(child, id);
    if (found) {
      return found;
    }
  }
  return null;
};

export function eventHost(native: any, create: any, render: any) {
  const log: any[] = [];
  let pointerContact: any[] = [];
  const responses: any[] = [];
  const registry = native.AppRegistry;
  let props: any;
  let layoutOwner: any;
  return (component: string, action: string) => {
    const rootTag = 1001 + controls.indexOf(component) * 10;
    const id = `event-${component}`;
    if (action === "Responder") {
      return responses.slice();
    }
    if (action === "Focus") {
      responses.length = 0;
      registry.registerComponent(
        id,
        () => () => eventControl(native, create, component, log, responses)
      );
      registry.runApplication(id, { rootTag });
      const mounted = render(rootTag).children[0]();
      props = resolve(mounted, id);
      layoutOwner = component === "ActivityIndicator" ? mounted.props : props;
    }
    if (!props) {
      throw Error(`Missing mounted ${id}`);
    }
    log.length = 0;
    const event = {
      target: { id },
      currentTarget: { id },
      clientX: 6,
      clientY: 9,
      offsetX: 2,
      offsetY: 3,
      element: props,
      listener: props
    };
    if (action === "CancelClick") {
      props.onClick(event);
      return log.slice();
    }
    if (action === "Layout") {
      const place = { x: 7, y: 11, width: 96, height: 42, element: layoutOwner };
      layoutOwner.onLayout(place);
      layoutOwner.onLayout({ ...place });
      layoutOwner.onLayout({ ...place, x: 12, y: 9, width: 103, height: 48 });
      return log.slice();
    }
    // ZX delivers pointer and touch notifications from the same contact.
    // Compare each stream with the corresponding Fabric event.
    if (["PointerDown", "PointerUp", "PointerCancel"].includes(action)) {
      return pointerContact;
    }
    if (action.startsWith("Pointer")) {
      const move = action === "PointerMove";
      props[`on${action}`]?.({
        ...event,
        clientX: move ? 23 : 6,
        clientY: move ? 27 : 9,
        offsetX: move ? 19 : 2,
        offsetY: move ? 21 : 3,
        pointerType: "mouse",
        button: 0,
        detail: 0,
        ctrlKey: move,
        shiftKey: !move,
        altKey: move
      });
      return log.slice();
    }
    if (action.startsWith("Touch")) {
      const phase = action.slice(5).toLowerCase();
      const shift = phase === "start" ? 0 : 4;
      const packet = {
        ...event,
        phase,
        rank: 0,
        pointerType: "touch",
        button: 0,
        detail: 0,
        ctrlKey: false,
        shiftKey: phase === "start",
        altKey: false,
        clientX: 6 + shift,
        clientY: 9 + shift,
        offsetX: 2 + shift,
        offsetY: 3 + shift
      };
      for (const capture of [true, false]) {
        props.onResponder?.({ ...packet, capture });
      }
      for (const capture of [true, false]) {
        Object.assign(packet, { capture });
        props.onTouch?.(packet);
      }
      if (phase === "end" || phase === "cancel") {
        for (const capture of [true, false]) {
          props.onResponder?.({ ...packet, capture, phase: "over" });
        }
      }
      pointerContact = log.filter((row) => row[0].startsWith("onPointer"));
      return log.filter((row) => !row[0].startsWith("onPointer"));
    }
    if (action !== "Click") {
      props[`on${action}Capture`]?.(id);
    }
    props[`on${action}`]?.(
      action !== "Click" && component === "TextInput"
        ? "input"
        : action === "Click"
          ? event
          : id
    );
    if (action === "Click") {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
    return log.slice();
  };
}
