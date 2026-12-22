import { wait, type Case } from "./case.ts";

/* Both sides call this inside a mounted component and render it twice. */
export const useHooks = (R: any, log: any[]): any => ({
  value: R.useAnimatedValue(3),
  point: R.useAnimatedValueXY({ x: 1, y: 2 }),
  color: R.useAnimatedColor("rgba(10, 20, 30, 0.5)"),
  size: R.useWindowDimensions(),
  scheme: R.useColorScheme(),
  log,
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
      run: () => {
        const size: any = R.Dimensions.get("window");
        const latest: any = renders[renders.length - 1].size;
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
      id: "usePressability.press",
      covers: ["usePressability"],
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
      covers: ["usePressability"],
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
