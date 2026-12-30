import type { Case } from "./case.ts";
import { exerciseEvent, eventMethods } from "./synthetic.ts";

export const editors = ["TextInput", "Switch", "ScrollView"];
export const editingID = (name: string) => `editing-${name}`;
export const editingTag = (name: string) => 6001 + 10 * editors.indexOf(name);

export function editor(R: any, create: any, name: string, log: any[]) {
  const watch = (action: string, read: (data: any) => any) => (event: any) => {
    log.push([action, read(event.nativeEvent), exerciseEvent(event)]);
  };
  const props: any = { nativeID: editingID(name) };
  if (name === "TextInput") {
    const text = (data: any) => data.text;
    props.onChange = watch("change", text);
    props.onChangeText = (value: string) => log.push(["text", value]);
    props.onKeyPress = watch("key", (data) => data.key);
    props.onSelectionChange = watch("selection", (data) => data.selection);
    props.onSubmitEditing = watch("submit", text);
    props.onEndEditing = watch("end", text);
  } else if (name === "Switch") {
    props.value = false;
    props.onChange = watch("change", (data) => data.value);
    props.onValueChange = (value: boolean) => log.push(["value", value]);
  } else {
    for (const action of [
      "Scroll",
      "ScrollBeginDrag",
      "ScrollEndDrag",
      "MomentumScrollBegin",
      "MomentumScrollEnd"
    ]) {
      props["on" + action] = watch(action, (data) => [
        data.contentOffset,
        data.contentSize,
        data.layoutMeasurement,
        data.contentInset,
        data.responderIgnoreScroll,
        ...(action === "Scroll" ? [] : [data.velocity])
      ]);
    }
  }
  return create(R[name], props);
}

const editingEvents = [
  "Change",
  "KeyPress",
  "SelectionChange",
  "SubmitEditing",
  "EndEditing"
];
const scrolling = [
  "ScrollBeginDrag",
  "Scroll",
  "ScrollEndDrag",
  "MomentumScrollBegin",
  "MomentumScrollEnd"
];
const fields = (type: string) => [type + ".nativeEvent", ...eventMethods(type)];

export function editing(read: (name: string) => any[]): Case[] {
  return editors.map((name) => ({
    id: `${name} input sequence`,
    covers:
      name === "TextInput"
        ? [
            "TextInputProps.onChangeText",
            ...editingEvents.flatMap((action) => [
              "TextInputProps.on" + action,
              ...fields("TextInput" + action + "Event")
            ])
          ]
        : name === "Switch"
          ? [
              "SwitchProps.onChange",
              "SwitchProps.onValueChange",
              ...fields("SwitchChangeEvent")
            ]
          : [
              ...scrolling.map((k) => "ScrollViewProps.on" + k),
              ...fields("ScrollEvent"),
              "NativeScrollEvent.contentInset",
              "NativeScrollEvent.responderIgnoreScroll",
              "NativeScrollEvent.contentOffset",
              "NativeScrollEvent.contentSize",
              "NativeScrollEvent.layoutMeasurement",
              "NativeScrollEvent.velocity"
            ],
    run: () => {
      const result = read(name);
      const expected =
        name === "TextInput"
          ? ["key", "change", "text", "selection", "key", "submit", "end"]
          : name === "Switch"
            ? ["change", "value"]
            : scrolling;
      if (result.map((item) => item[0]).join(",") !== expected.join(",")) {
        throw Error(`Missing ${name} events: ${result.map((item) => item[0])}`);
      }
      return result;
    }
  }));
}
