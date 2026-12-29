import { wait, type Case } from "./case.ts";
import { controlTree } from "./accessibility.ts";

export const pressControls = [
  "Pressable",
  "Text",
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableNativeFeedback",
  "TouchableWithoutFeedback"
];
export const pressTag = (name: string, mode: string) =>
  12001 +
  30 * pressControls.indexOf(name) +
  ["normal", "disabled", "delayed"].indexOf(mode) * 10;
export const pressID = (name: string, mode: string) => `press-${name}-${mode}`;
const callbacks = ["onPressIn", "onPressOut", "onPress", "onLongPress"];

export function pressTree(R: any, create: any, name: string, mode: string, log: any[]) {
  const props: any = {
    nativeID: pressID(name, mode),
    disabled: mode === "disabled",
    style: { width: 90, height: 60 }
  };
  if (name !== "Text") {
    props.delayLongPress = 65;
  }
  if (mode === "delayed") {
    if (name === "Pressable") {
      props.unstable_pressDelay = 75;
    } else {
      props.delayPressIn = 75;
      props.delayPressOut = 80;
    }
    props.delayLongPress = 2000;
  }
  for (const key of name === "Pressable" ? [...callbacks, "onPressMove"] : callbacks) {
    props[key] = (event: any) => {
      const { pageX, pageY } = event.nativeEvent;
      log.push([key, pageX, pageY]);
    };
  }
  return controlTree(R, create, name, props);
}

type Target = { log: any[]; send: (phase: string) => void; close: () => void };

export function presses(mount: (name: string, mode: string) => Target): Case[] {
  return pressControls.map((name) => ({
    id: `${name} press sequences`,
    covers: [
      ...callbacks,
      "disabled",
      ...(name === "Text"
        ? []
        : [
            "delayLongPress",
            ...(name === "Pressable"
              ? ["unstable_pressDelay", "onPressMove"]
              : ["delayPressIn", "delayPressOut"])
          ])
    ].map((key) => `${name}Props.${key}`),
    run: async () => {
      const traces: any[] = [];
      for (const disabled of [false, true]) {
        const { log, send, close } = mount(name, disabled ? "disabled" : "normal");
        try {
          for (const gesture of disabled ? ["tap"] : ["tap", "cancel", "hold"]) {
            log.length = 0;
            send("Start");
            if (gesture === "hold") {
              await wait(name === "Text" ? 650 : 245);
              if (!log.some((row) => row[0] === "onLongPress")) {
                throw Error(`Missing long press on ${name}`);
              }
            }
            send(gesture === "cancel" ? "Cancel" : "End");
            await wait(180);
            if (
              !disabled &&
              gesture === "tap" &&
              !["onPressIn", "onPress", "onPressOut"].every((key) =>
                log.some((row) => row[0] === key)
              )
            ) {
              throw Error(`Incomplete tap on ${name} ${JSON.stringify(log)}`);
            }
            traces.push(log.slice());
          }
        } finally {
          close();
        }
      }
      if (name !== "Text") {
        const { log, send, close } = mount(name, "delayed");
        try {
          send("Start");
          traces.push(log.slice());
          await wait(250);
          traces.push(log.slice());
          if (name === "Pressable") {
            send("Move");
          }
          send("End");
          traces.push(log.slice());
          await wait(180);
          traces.push(log.slice());
          if (name === "Pressable" && !log.some((row) => row[0] === "onPressMove")) {
            throw Error("Missing press movement");
          }
        } finally {
          close();
        }
      }
      return traces;
    }
  }));
}
