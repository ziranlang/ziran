import { wait, type Case } from "./case.ts";
import { pressControls } from "./presses.ts";

/* How far a finger may leave a control before its press ends, and what its return does.
 * Every control is 90 by 60 in the corner of its surface. */
const offsets: Record<string, any> = {
  usual: undefined,
  sides: { right: 60, bottom: 60 },
  number: 5
};
export const modes = Object.keys(offsets);
export const retentionTag = (name: string, mode: string) =>
  20001 + pressControls.indexOf(name) * 30 + modes.indexOf(mode) * 10;
export const retentionID = (name: string, mode: string) => `retention-${name}-${mode}`;
const callbacks = ["onPressIn", "onPressOut", "onPress", "onLongPress"];
const paths = [
  [40, 70, 90, 120, 40],
  [40, 90],
  [40, 120]
];

export function retentionTree(
  R: any,
  create: any,
  name: string,
  mode: string,
  log: any[]
) {
  const box = { width: 90, height: 60 };
  const props: any = { nativeID: retentionID(name, mode), delayLongPress: 60 };
  if (offsets[mode] !== undefined) {
    props.pressRetentionOffset = offsets[mode];
  }
  for (const key of callbacks) {
    props[key] = (event: any) => log.push([key, event.nativeEvent.pageX]);
  }
  if (name === "Text") {
    return create(R.Text, { ...props, style: box }, "press");
  }
  // These two give their handlers to the child, which then is the box.
  const child = ["TouchableWithoutFeedback", "TouchableNativeFeedback"].includes(name);
  return create(
    R[name],
    child ? props : { ...props, style: box },
    create(R.View, child ? { style: box } : {})
  );
}

export type Finger = {
  log: any[];
  send: (phase: "Start" | "Move" | "End", shift: number) => void;
  close: () => void;
};

export function retention(mount: (name: string, mode: string) => Finger): Case[] {
  return pressControls.map((name) => ({
    id: `${name} press retention`,
    covers: [`${name}Props.pressRetentionOffset`],
    run: async () => {
      const traces: any[] = [];
      for (const mode of modes) {
        const { log, send, close } = mount(name, mode);
        try {
          for (const path of paths) {
            log.length = 0;
            send("Start", 0);
            for (const [i, shift] of path.entries()) {
              if (i && shift < path[i - 1]) {
                // The end of the first press is told before that of the second one.
                await wait(25);
              }
              send("Move", shift);
              log.push(shift);
            }
            send("End", path[path.length - 1]);
            await wait(180);
            traces.push(log.slice());
          }
        } finally {
          close();
        }
      }
      return traces;
    }
  }));
}
