import { fails, wait, type Case } from "./case.ts";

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
  /** Values that tell LOG of every change. */
  const values = (log: any[], count: number) =>
    Array.from({ length: count }, (_, i) => {
      const value = new R.Animated.Value(0);
      value.addListener((to: any) => log.push([i, to.value]));
      return value;
    });
  /** RUN gets a view, and tells it that its layout starts at X. */
  const layouts = async (
    run: (view: any, tell: (x: number) => Promise<void>, log: any[]) => any
  ) => {
    const ref: any = { current: null },
      log: any[] = [];
    const page = await mount(create(R.View, { ref, nativeID: "own" }));
    try {
      const tell = async (x: number) => {
        await wait(30);
        page.layout({ x, y: x + 10, width: x + 20, height: x + 30 });
        await wait(30);
        log.push("told");
      };
      return [await run(ref.current, tell, log), log];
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
    {
      id: "Animated.attachNativeEvent lets an event of a view move values",
      covers: ["Animated.attachNativeEvent"],
      run: () =>
        layouts(async (view, tell, log) => {
          const [x, size, unused] = values(log, 3);
          const link = R.Animated.attachNativeEvent(view, "onLayout", [
            { nativeEvent: { layout: { x, height: size } } }
          ]);
          await tell(3);
          link.detach();
          await tell(4);
          const place = new R.Animated.ValueXY();
          place.addListener((to: any) => log.push([to.x, to.y]));
          const other = R.Animated.attachNativeEvent(view, "onLayout", [
            { nativeEvent: { layout: place } }
          ]);
          await tell(5);
          other.detach();
          return fails(() =>
            R.Animated.attachNativeEvent(view, "onLayout", [{ layout: { unused } }])
          );
        })
    },
    {
      id: "Animated.Event hands an event to values and listeners",
      covers: ["Animated.Event"],
      run: () =>
        layouts(async (view, tell, log) => {
          const [x, y] = values(log, 2),
            told = (event: any) => log.push(["told", event.nativeEvent.layout.x]),
            more = () => log.push("more"),
            map = [{ nativeEvent: { layout: { x } } }],
            packet = (x: number) => ({ nativeEvent: { layout: { x } } });
          const plain = new R.Animated.Event(map, {
            useNativeDriver: false,
            listener: told
          });
          plain.__getHandler()(packet(1));
          plain.__addListener(more);
          plain.__getHandler()(packet(2));
          plain.__removeListener(told);
          plain.__getHandler()(packet(3));
          const native = new R.Animated.Event([{ nativeEvent: { layout: { y } } }], {
            useNativeDriver: true
          });
          native.__attach(view, "onLayout");
          await tell(6);
          native.__detach(view, "onLayout");
          await tell(7);
          return [
            fails(() => plain.__attach(view, "onLayout")),
            fails(() => plain.__detach(view, "onLayout"))
          ];
        })
    },
    {
      id: "Animated.Node tells its listeners of a value",
      covers: ["Animated.Node"],
      run: async () => {
        const log: any[] = [],
          value = new R.Animated.Value(2),
          sum = R.Animated.add(value, 1);
        const seen: any[] = [
          value instanceof R.Animated.Node,
          sum instanceof R.Animated.Node,
          value instanceof R.Animated.Value,
          sum instanceof R.Animated.Value,
          new R.Animated.ValueXY() instanceof R.Animated.ValueXY,
          new R.Animated.Color("red") instanceof R.Animated.Color,
          new R.Animated.Color("red") instanceof R.Animated.Node,
          value.interpolate({ inputRange: [0, 1], outputRange: [0, 2] }) instanceof
            R.Animated.Interpolation,
          value.hasListeners()
        ];
        value.addListener((to: any) => log.push(to.value));
        const second = value.addListener((to: any) => log.push(-to.value));
        value.setValue(4);
        value.removeListener(second);
        value.setValue(5);
        seen.push(value.hasListeners());
        value.removeAllListeners();
        value.setValue(6);
        return [...seen, value.hasListeners(), log, sum.toJSON(), value.toJSON()];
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
