import { resolve } from "./event-host.ts";
import { retentionID, retentionTag, retentionTree, type Finger } from "./retention.ts";

/** Send the renderer's packets, which name the box that took the finger. */
export function retentionHost(R: any, create: any, render: any) {
  return (name: string, mode: string): Finger => {
    const log: any[] = [],
      id = retentionID(name, mode),
      rootTag = retentionTag(name, mode);
    R.AppRegistry.registerComponent(
      id,
      () => () => retentionTree(R, create, name, mode, log)
    );
    R.AppRegistry.runApplication(id, { rootTag });
    const props = resolve(render(rootTag), id);
    if (!props) {
      throw Error(`Missing ${id}`);
    }
    return {
      log,
      close: () => R.AppRegistry.unmountApplicationComponentAtRootTag(rootTag),
      send: (phase, shift) => {
        const event = {
          pointerType: "touch",
          clientX: 6 + shift,
          clientY: 9 + shift,
          offsetX: 6 + shift,
          offsetY: 9 + shift,
          box: { x: 0, y: 0, width: 90, height: 60 }
        };
        const respond = (phase: string) => {
          for (const capture of [true, false]) {
            props.onResponder({ ...event, capture, rank: 0, phase });
          }
        };
        respond(phase.toLowerCase());
        const handlers = {
          Start: "onPointerDown",
          Move: "onPointerMove",
          End: "onPointerUp"
        };
        props[handlers[phase]]?.(event);
        if (phase === "End") {
          respond("over");
        }
      }
    };
  };
}
