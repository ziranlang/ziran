import { wait, type Case } from "./case.ts";

/* Both sides call this inside a mounted component and render it twice. */
export const useHooks = (R: any, log: any[]): any => ({
  value: R.useAnimatedValue(3),
  point: R.useAnimatedValueXY({ x: 1, y: 2 }),
  color: R.useAnimatedColor("rgba(10, 20, 30, 0.5)"),
  size: R.useWindowDimensions(),
  scheme: R.useColorScheme(),
  log,
  disabled: R.usePressability({ disabled: true }),
  exclusive: R.usePressability({
    blockNativeResponder: true,
    cancelable: false,
    minPressDuration: 0,
    onPressMove: (event: any) => log.push(["move", event.nativeEvent.timestamp]),
    onPressIn: () => log.push("in"),
    onPressOut: () => log.push("out")
  }),
  delayed: R.usePressability({
    delayPressIn: 40,
    delayLongPress: 50,
    delayPressOut: 60,
    minPressDuration: 0,
    onPressIn: () => log.push("in"),
    onPressOut: () => log.push("out"),
    onLongPress: () => log.push("long")
  }),
  told: R.usePressability({
    hitSlop: 4,
    pressRectOffset: { top: 9, left: 9, right: 9, bottom: 9 },
    android_disableSound: true,
    onPress: () => log.push("press"),
    onFocus: (event: any) => log.push(["focus", event]),
    onBlur: (event: any) => log.push(["blur", event])
  }),
  handlers: R.usePressability({
    onPressIn: () => log.push("in"),
    onPressOut: () => log.push("out"),
    onPress: () => log.push("press"),
    onLongPress: () => log.push("long")
  })
});

const touch = (time: number): any => ({
  persist: () => true,
  stopPropagation: () => true,
  currentTarget: 1,
  target: 1,
  nativeEvent: { pageX: 5, pageY: 5, touches: [], changedTouches: [], timestamp: time }
});

export const hooks = (R: any, renders: any): Case[] => {
  const [first, second]: any = renders;
  return [
    {
      id: "useAnimatedValue",
      covers: ["useAnimatedValue"],
      run: () => [first.value.__getValue(), first.value === second.value]
    },
    {
      id: "useAnimatedValueXY",
      covers: ["useAnimatedValueXY"],
      run: () => [first.point.__getValue(), first.point === second.point]
    },
    {
      id: "useAnimatedColor",
      covers: ["useAnimatedColor"],
      run: () => [first.color.__getValue(), first.color === second.color]
    },
    {
      id: "useWindowDimensions",
      covers: ["useWindowDimensions"],
      run: async () => {
        const size: any = R.Dimensions.get("window");
        let latest: any = renders[renders.length - 1].size;
        // An earlier case changed the size and restored it. The render can follow later.
        for (let i = 0; i < 100 && latest.width !== size.width; i++) {
          await wait(20);
          latest = renders[renders.length - 1].size;
        }
        return [
          Object.keys(latest).sort(),
          latest.width === size.width,
          latest.height === size.height,
          latest.scale === size.scale
        ];
      }
    },
    {
      id: "useColorScheme",
      covers: ["useColorScheme"],
      run: () => (first.scheme ?? "none") === (R.Appearance.getColorScheme() ?? "none")
    },
    {
      id: "usePressability.disabled",
      covers: [
        "PressabilityConfig.disabled",
        "PressabilityEventHandlers.onStartShouldSetResponder"
      ],
      run: () => [
        first.handlers.onStartShouldSetResponder(),
        first.disabled.onStartShouldSetResponder()
      ]
    },
    {
      id: "usePressability.focus and click",
      covers: [
        "PressabilityConfig.onFocus",
        "PressabilityConfig.onBlur",
        ...["onFocus", "onBlur", "onClick"].map(
          (name) => `PressabilityEventHandlers.${name}`
        )
      ],
      run: () => {
        const { told, log } = first;
        told.onFocus("in");
        told.onBlur("out");
        // A click of a screen reader is a press, one of a pointer has been one already.
        told.onClick(touch(1));
        told.onClick({ ...touch(1), nativeEvent: { pointerType: "touch" } });
        told.onClick({ ...touch(1), target: 2 });
        return log.splice(0, log.length);
      }
    },
    {
      id: "usePressability leaves pointers to other events",
      covers: ["onPointerEnter", "onPointerLeave"].map(
        (name) => `PressabilityEventHandlers.${name}`
      ),
      // They need a switch of React Native that is off.
      run: () =>
        ["onPointerEnter", "onPointerLeave", "onMouseEnter", "onMouseLeave"].map(
          (name) => typeof first.exclusive[name]
        )
    },
    {
      id: "usePressability.exclusive",
      covers: [
        "PressabilityConfig.cancelable",
        "PressabilityConfig.blockNativeResponder",
        "PressabilityConfig.onPressMove",
        "PressabilityConfig.minPressDuration",
        "PressabilityEventHandlers.onResponderMove",
        "PressabilityEventHandlers.onResponderTerminate",
        "PressabilityEventHandlers.onResponderTerminationRequest"
      ],
      run: () => {
        const { exclusive, log } = first;
        const blocks = exclusive.onResponderGrant(touch(1));
        exclusive.onResponderMove(touch(2));
        const yields = exclusive.onResponderTerminationRequest();
        exclusive.onResponderTerminate(touch(3));
        return [blocks, yields, log.splice(0, log.length)];
      }
    },
    {
      id: "usePressability.delayed",
      covers: [
        "PressabilityConfig.delayPressIn",
        "PressabilityConfig.delayLongPress",
        "PressabilityConfig.delayPressOut"
      ],
      run: async () => {
        const { delayed, log } = first;
        delayed.onResponderGrant(touch(1));
        const immediate = log.splice(0, log.length);
        await wait(250);
        delayed.onResponderRelease(touch(2));
        const released = log.splice(0, log.length);
        await wait(200);
        return [immediate, released, log.splice(0, log.length)];
      }
    },
    {
      id: "usePressability.press",
      covers: [
        "usePressability",
        "PressabilityConfig.onPressIn",
        "PressabilityConfig.onPressOut",
        "PressabilityConfig.onPress"
      ],
      run: async () => {
        const { handlers, log } = first;
        const accepted: any = handlers.onStartShouldSetResponder();
        handlers.onResponderGrant(touch(1));
        handlers.onResponderRelease(touch(2));
        await wait(200);
        return [accepted, log.splice(0, log.length)];
      }
    },
    {
      id: "usePressability.longPress",
      covers: [
        "usePressability",
        "PressabilityConfig.onLongPress",
        "PressabilityEventHandlers.onResponderGrant",
        "PressabilityEventHandlers.onResponderRelease"
      ],
      run: async () => {
        const { handlers, log } = first;
        handlers.onResponderGrant(touch(1));
        await wait(700);
        handlers.onResponderRelease(touch(2));
        await wait(200);
        return log.splice(0, log.length);
      }
    },
    {
      id: "usePressability.terminate",
      covers: ["usePressability"],
      run: async () => {
        const { handlers, log } = first;
        handlers.onResponderGrant(touch(1));
        const yields: any = handlers.onResponderTerminationRequest();
        handlers.onResponderTerminate(touch(2));
        await wait(200);
        return [yields, log.splice(0, log.length)];
      }
    }
  ];
};
