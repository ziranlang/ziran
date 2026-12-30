import { wait, type Case } from "./case.ts";

/* How a control looks before, during and after a press. A host presses the control
 * that has the nativeID "own" and reads its ground and the opacity of "inner". */
export type Held = {
  press: () => void;
  release: () => void;
  /** One finger starts, moves or ends, and those of DOWN are on the glass. */
  finger: (phase: "start" | "move" | "end", id: number, down: number[]) => void;
  /** The ground as 0xAARRGGBB, or null, and the opacity of the inner view and its own. */
  look: () => { ground: number | null; inner: number; own: number };
  /** How often a press made a sound since the control was mounted. */
  sounds: () => number;
  close: () => void;
};
export type HoldHost = (element: any) => Promise<Held>;

export function feedbackCases(R: any, create: any, mount: HoldHost): Case[] {
  const inner = (props = {}) =>
    create(R.View, { nativeID: "inner", style: { width: 9, height: 9 }, ...props });
  const looks = async (element: any) => {
    const page = await mount(element),
      seen: any[] = [page.look()];
    try {
      page.press();
      await wait(250);
      seen.push(page.look());
      page.release();
      await wait(400);
      return [...seen, page.look()];
    } finally {
      page.close();
    }
  };
  const highlight = (props: any) =>
    create(R.TouchableHighlight, { nativeID: "own", onPress() {}, ...props }, inner());
  const pressed = async (name: string, props: any, id: string, held = 40) => {
    const log: any[] = [];
    for (const key of ["onPressIn", "onPressOut", "onPress"]) {
      props[key] = (event: any) =>
        log.push([key, event.nativeEvent.pageX, event.nativeEvent.pageY]);
    }
    const page = await mount(create(R[name], { [id]: "own", ...props }));
    try {
      page.press();
      await wait(held);
      page.release();
      await wait(200);
      return log;
    } finally {
      page.close();
    }
  };
  const sounds = async (name: string, props: any) => {
    const page = await mount(
      name === "Button"
        ? create(R.Button, { testID: "own", title: "go", ...props })
        : create(R[name], { nativeID: "own", ...props }, inner())
    );
    page.press();
    await wait(40);
    page.release();
    await wait(200);
    page.close();
    return page.sounds();
  };
  return [
    ...[
      ["Pressable", "android_disableSound"],
      ["TouchableOpacity", "touchSoundDisabled"],
      ["TouchableHighlight", "touchSoundDisabled"],
      ["TouchableWithoutFeedback", "touchSoundDisabled"],
      ["TouchableNativeFeedback", "touchSoundDisabled"],
      ["Button", "touchSoundDisabled"]
    ].map(([name, property]) => ({
      id: `${name} makes a sound`,
      covers: [`${name}Props.${property}`],
      run: async () => {
        const onPress = () => {};
        return [
          await sounds(name, { onPress }),
          await sounds(name, { onPress, [property]: true }),
          await sounds(name, { onPress, [property]: false }),
          await sounds(name, { onPress, disabled: true })
        ];
      }
    })),
    ...["ScrollView", "FlatList", "SectionList", "VirtualizedList"].map((name) => ({
      id: `${name} tells of a second finger`,
      covers: [`${name}Props.onResponderStart`],
      run: async () => {
        const log: any[] = [],
          props: any = {
            nativeID: "own",
            onMoveShouldSetResponder: () => true,
            renderItem: () => inner(),
            ...(name === "SectionList" ? { sections: [{ data: [1] }] } : { data: [1] }),
            ...(name === "VirtualizedList"
              ? {
                  getItem: (data: any, i: number) => data[i],
                  getItemCount: () => 1
                }
              : {})
          };
        for (const key of ["Grant", "Start", "Move", "End", "Release"]) {
          props[`onResponder${key}`] = (event: any) =>
            log.push([key, event.nativeEvent.touches.length]);
        }
        const page = await mount(create(R[name], props));
        page.finger("start", 0, [0]);
        page.finger("move", 0, [0]);
        page.finger("start", 1, [0, 1]);
        page.finger("move", 1, [0, 1]);
        page.finger("end", 1, [0]);
        page.finger("end", 0, []);
        page.close();
        return log;
      }
    })),
    {
      id: "TextInput tells of a press",
      covers: ["onPress", "onPressIn", "onPressOut"].map(
        (name) => `TextInputProps.${name}`
      ),
      run: async () => [
        await pressed("TextInput", {}, "nativeID"),
        await pressed("TextInput", { editable: false }, "nativeID")
      ]
    },
    {
      id: "Button tells of a press",
      covers: ["ButtonProps.onPress"],
      run: async () => [
        await pressed("Button", { title: "go" }, "testID"),
        await pressed("Button", { title: "go", disabled: true }, "testID")
      ]
    },
    {
      id: "TouchableHighlight shows its underlay while it is held",
      covers: [
        "activeOpacity",
        "underlayColor",
        "onShowUnderlay",
        "onHideUnderlay"
      ].map((name) => `TouchableHighlightProps.${name}`),
      run: async () => {
        const log: string[] = [];
        return [
          await looks(
            highlight({
              activeOpacity: 0.25,
              underlayColor: "red",
              onShowUnderlay: () => log.push("shown"),
              onHideUnderlay: () => log.push("hidden")
            })
          ),
          await looks(highlight({})),
          log
        ];
      }
    },
    {
      id: "TouchableOpacity fades while it is held",
      covers: ["TouchableOpacityProps.activeOpacity"],
      run: async () => {
        const seen: any[] = [];
        for (const activeOpacity of [undefined, 0.5]) {
          const props = { nativeID: "own", onPress() {}, activeOpacity };
          seen.push(await looks(create(R.TouchableOpacity, props, inner())));
        }
        return seen;
      }
    },
    {
      id: "TouchableHighlight drawn as pressed",
      covers: ["TouchableHighlightProps.testOnly_pressed"],
      run: async () => {
        const page = await mount(
          highlight({
            testOnly_pressed: true,
            underlayColor: "blue",
            activeOpacity: 0.5
          })
        );
        const seen = page.look();
        page.close();
        return seen;
      }
    },
    {
      id: "Pressable tells its style and children of a press",
      covers: ["PressableProps.testOnly_pressed", "PressableStateCallbackType.pressed"],
      run: async () => {
        const seen: any[] = [];
        for (const pressed of [false, true]) {
          const page = await mount(
            create(
              R.Pressable,
              {
                nativeID: "own",
                testOnly_pressed: pressed,
                style: (state: any) => ({
                  backgroundColor: state.pressed ? "red" : "blue"
                })
              },
              (state: any) =>
                state.pressed ? inner({ style: { opacity: 0.5 } }) : inner()
            )
          );
          seen.push(page.look());
          page.close();
        }
        return seen;
      }
    }
  ];
}
