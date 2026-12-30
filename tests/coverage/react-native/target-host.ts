import { targetEvents, targetID, targetTag, targetTree } from "./targets.ts";
import { resolve } from "./event-host.ts";

/** Sends the events of targets.ts as ZX does, with the elements that it names. */
export function targetHost(R: any, create: any, render: any) {
  return async (name: string) => {
    const log: any[] = [];
    const registry = R.AppRegistry,
      rootTag = targetTag(name),
      id = targetID(name);
    registry.registerComponent(id, () => () => targetTree(R, create, name, log));
    registry.runApplication(id, { rootTag });
    try {
      const page = render(rootTag);
      const inside = resolve(page, id),
        around = resolve(page, "around-" + name);
      const packet: any = {
        element: inside,
        clientX: 6,
        clientY: 9,
        offsetX: 2,
        offsetY: 3,
        pointerType: "touch",
        button: 0,
        detail: 0
      };
      const tell = (props: any, handler: string, more: any = {}) =>
        props[handler]?.({ ...packet, listener: props, ...more });
      const contact = (handler: string, phase: string) => {
        const all = [around, inside].filter((props) => props[handler]);
        const event = { ...packet, phase };
        for (const capture of [true, false]) {
          const order = capture ? all : [...all].reverse();
          for (const props of order) {
            Object.assign(event, {
              capture,
              listener: props,
              rank: all.indexOf(props)
            });
            props[handler](event);
          }
        }
      };
      for (const event of targetEvents[name]) {
        if (event === "Touch") {
          // As pointer.c does it: the responder, the press, the listeners of touches.
          contact("onResponder", "start");
          tell(inside, "onPointerDown");
          contact("onTouch", "start");
          contact("onResponder", "end");
          if (name === "Text") {
            tell(inside, "onClick");
          }
          tell(inside, "onPointerUp");
          contact("onTouch", "end");
          contact("onResponder", "over");
        } else if (event === "PointerMove" || event === "Click") {
          tell(inside, "on" + event);
          tell(around, "on" + event);
        } else if (event === "Layout") {
          inside.onLayout({ x: 1, y: 2, width: 3, height: 4, element: inside });
        } else if (event === "AccessibilityAction") {
          inside.accessibilityActions.perform("activate");
        } else if (event === "Focus" || event === "Blur") {
          inside[`on${event}Capture`]?.(id);
          around[`on${event}Capture`]?.(id);
        }
      }
      return log;
    } finally {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
