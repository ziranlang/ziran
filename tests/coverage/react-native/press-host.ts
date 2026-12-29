import { pressID, pressTag, pressTree } from "./presses.ts";
import { resolve } from "./event-host.ts";

export function pressHost(R: any, create: any, render: any) {
  return (name: string, mode: string) => {
    const log: any[] = [],
      id = pressID(name, mode),
      rootTag = pressTag(name, mode);
    const registry = R.AppRegistry;
    registry.registerComponent(id, () => () => pressTree(R, create, name, mode, log));
    registry.runApplication(id, { rootTag });
    const props = resolve(render(rootTag), id);
    if (!props) {
      throw Error(`Missing ${id}`);
    }
    return {
      log,
      close: () => registry.unmountApplicationComponentAtRootTag(rootTag),
      send: (phase: string) => {
        const start = phase === "Start",
          shift = start ? 0 : 4;
        const event = {
          pointerType: "touch",
          clientX: 6 + shift,
          clientY: 9 + shift,
          offsetX: 2 + shift,
          offsetY: 3 + shift,
          target: { id },
          currentTarget: { id }
        };
        const respond = (phase: string) => {
          for (const capture of [true, false]) {
            props.onResponder?.({ ...event, capture, rank: 0, phase });
          }
        };
        respond(phase.toLowerCase());
        const handler = start
          ? "onPointerDown"
          : phase === "Move"
            ? "onPointerMove"
            : phase === "End"
              ? "onPointerUp"
              : "onPointerCancel";
        props[handler]?.(event);
        if (!start && phase !== "Move") {
          respond("over");
        }
      }
    };
  };
}
