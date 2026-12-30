import { wait, type Case } from "./case.ts";

/* Views whose style changes by itself: one that gives way to the keyboard, and the
 * animated ones. A host reads a few numbers from the style of "own" and "child". */
export type Numbers = Record<string, number | null>;
export type Moving = {
  /** Tell the view "own" of its place. */
  layout: (place: { x: number; y: number; width: number; height: number }) => void;
  /** The height, lower padding, opacity and shift down of the view with an id. */
  style: (id: string) => Numbers;
  /** The lower end that the box between "own" and "child" has. */
  between: () => number | null;
  ids: () => string[];
  close: () => void;
};
export type MoveHost = (element: any) => Promise<Moving>;

const place = { x: 0, y: 100, width: 300, height: 500 };

export function movingCases(R: any, create: any, mount: MoveHost): Case[] {
  const child = () => create(R.View, { nativeID: "child" });
  const keyboard = async (name: string, height = 200) => {
    const screenY = 640 - height;
    R.DeviceEventEmitter.emit(name, {
      duration: 0,
      easing: "keyboard",
      endCoordinates: { screenX: 0, screenY, width: 360, height }
    });
    await wait(120);
  };
  const avoid = async (props: any, look: (page: Moving) => any) => {
    const page = await mount(
      create(R.KeyboardAvoidingView, { nativeID: "own", ...props }, child())
    );
    await wait(20);
    try {
      page.layout(place);
      await wait(20);
      const seen = [look(page)];
      await keyboard("keyboardDidShow");
      seen.push(look(page));
      await keyboard("keyboardDidShow", 260);
      seen.push(look(page));
      await keyboard("keyboardDidHide", 0);
      return [...seen, look(page)];
    } finally {
      page.close();
    }
  };
  const padding = (page: Moving) => page.style("own").paddingBottom;
  const boxes: [name: string, props: any, words?: string][] = [
    ["View", {}],
    ["Text", {}, "words"],
    ["Text", { onPress: () => {}, onLongPress: () => {} }, "words"],
    ["Image", { source: { uri: "a.png" } }],
    ["ScrollView", {}]
  ];
  return [
    {
      id: "KeyboardAvoidingView leaves room below",
      covers: ["behavior", "style", "nativeID"].map(
        (name) => `KeyboardAvoidingViewProps.${name}`
      ),
      run: async () => [
        await avoid({ behavior: "padding" }, padding),
        await avoid({ behavior: "padding", style: { paddingBottom: 9 } }, padding),
        await avoid({ style: { paddingBottom: 9 } }, padding)
      ]
    },
    {
      id: "KeyboardAvoidingView gets lower",
      covers: ["KeyboardAvoidingViewProps.behavior"],
      run: () => avoid({ behavior: "height" }, (page) => page.style("own").height)
    },
    {
      id: "KeyboardAvoidingView lifts its content",
      covers: ["behavior", "contentContainerStyle"].map(
        (name) => `KeyboardAvoidingViewProps.${name}`
      ),
      run: () =>
        avoid(
          { behavior: "position", contentContainerStyle: { opacity: 0.5 } },
          (page) => page.between()
        )
    },
    {
      id: "KeyboardAvoidingView with an offset",
      covers: ["KeyboardAvoidingViewProps.keyboardVerticalOffset"],
      run: () => avoid({ behavior: "padding", keyboardVerticalOffset: 30 }, padding)
    },
    {
      id: "KeyboardAvoidingView turned off",
      covers: ["KeyboardAvoidingViewProps.enabled"],
      run: () => avoid({ behavior: "padding", enabled: false }, padding)
    },
    ...boxes.map(([name, props, words]) => ({
      id: `Animated.${name} ${Object.keys(props)} follows a value`,
      covers: [`Animated.${name}`],
      run: async () => {
        const fade = new R.Animated.Value(0.25),
          down = new R.Animated.Value(3);
        const page = await mount(
          create(
            R.Animated[name],
            {
              ...props,
              nativeID: "own",
              style: { opacity: fade, transform: [{ translateY: down }] }
            },
            ...(words ? [words] : name === "Image" ? [] : [child()])
          )
        );
        const look = () => {
          const { opacity, shift } = page.style("own");
          return [opacity, shift];
        };
        const seen = [look()];
        fade.setValue(0.75);
        down.setValue(8);
        await wait(40);
        seen.push(look());
        page.close();
        return seen;
      }
    })),
    {
      id: "Animated.createAnimatedComponent follows a property",
      covers: ["Animated.createAnimatedComponent"],
      run: async () => {
        const seen: any[] = [];
        const Meter = ({ level }: any) => {
          seen.push(typeof level === "function" ? level() : level);
          return child();
        };
        const Own = R.Animated.createAnimatedComponent(Meter),
          level = new R.Animated.Value(2);
        const page = await mount(create(Own, { level }));
        const first = seen.at(-1);
        const drawn = page.ids().includes("child");
        level.setValue(5);
        await wait(60);
        page.close();
        return [first, seen.at(-1), drawn];
      }
    },
    ...["FlatList", "SectionList"].map((name) => ({
      id: `Animated.${name} draws its rows`,
      covers: [`Animated.${name}`],
      run: async () => {
        const data = [1, 2, 3];
        const page = await mount(
          create(R.Animated[name], {
            ...(name === "FlatList" ? { data } : { sections: [{ data }] }),
            keyExtractor: (item: any) => String(item),
            renderItem: ({ item }: any) => create(R.View, { nativeID: `row-${item}` })
          })
        );
        const rows = page.ids().filter((id) => id.startsWith("row-"));
        page.close();
        return rows;
      }
    }))
  ];
}
