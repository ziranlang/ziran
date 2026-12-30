import type { Case } from "./case.ts";

/* What surrounds a program: how an application is made and wrapped, native components by
 * name, and views by number. */
export type Running = { ids: () => string[]; grounds: () => string[] };
export type Launch = (key: string, parameters: any) => Promise<Running>;
export type Drawn = (element: any) => Promise<string[]>;

export function surroundCases(
  R: any,
  create: any,
  trees: () => any,
  launch: Launch,
  drawn: Drawn
): Case[] {
  const all = (owner: string, names: string) =>
    names.split(" ").map((name) => `${owner}.${name}`);
  const box = (nativeID: string, ...children: any[]) =>
    create(R.View, { nativeID }, ...children);
  const views = () => {
    const { root, first, second, inner } = trees().View;
    return [root, first, second, inner].map((view) => R.findNodeHandle(view));
  };
  const answer = (run: (...values: any[]) => void) => {
    let found: any = "nothing";
    run((...values: any[]) => (found = values));
    return found;
  };
  return [
    {
      id: "AppRegistry wraps every application",
      covers: [
        ...all(
          "AppRegistry",
          "setWrapperComponentProvider setRootViewStyleProvider " +
            "setComponentProviderInstrumentationHook setSurfaceProps"
        ),
        "WrapperComponentProvider",
        "RootViewStyleProvider",
        "ComponentProviderInstrumentationHook"
      ],
      run: async () => {
        const A = R.AppRegistry,
          log: any[] = [];
        A.registerComponent("surrounded", () => (props: any) => {
          log.push([props.name, typeof props.rootTag]);
          return box(`app-${props.name}`);
        });
        A.setComponentProviderInstrumentationHook((provider: any) => {
          log.push("made");
          return provider();
        });
        A.setWrapperComponentProvider(({ initialProps }: any, key: string) => {
          log.push([initialProps.name, key]);
          return (props: any) =>
            box(`wrapper-${props.initialProps.name}`, props.children);
        });
        A.setRootViewStyleProvider(({ initialProps }: any) => ({
          backgroundColor: initialProps.color
        }));
        try {
          const rootTag = 24601;
          const page = await launch("surrounded", {
            rootTag,
            initialProps: { name: "one", color: "#102030" }
          });
          return [page.ids(), page.grounds(), log];
        } finally {
          A.setComponentProviderInstrumentationHook((provider: any) => provider());
          A.setWrapperComponentProvider(null);
          A.setRootViewStyleProvider(null);
        }
      }
    },
    {
      id: "NativeComponentRegistry gives a view or nothing",
      covers: all(
        "NativeComponentRegistry",
        "get getWithFallback_DEPRECATED setRuntimeConfigProvider"
      ),
      run: async () => {
        const N = R.NativeComponentRegistry,
          config = (uiViewClassName: string) => () => ({
            uiViewClassName,
            validAttributes: { nativeID: true }
          });
        // This view has no component of its own, so React Native hasn't met it yet.
        const known = "RCTSafeAreaView";
        N.setRuntimeConfigProvider((name: string) =>
          name === known ? { native: false, verify: false } : null
        );
        const area = N.getWithFallback_DEPRECATED(known, config(known)),
          missing = N.getWithFallback_DEPRECATED("Nowhere", config("Nowhere"));
        return drawn(
          box(
            "outside",
            create(area, { nativeID: "known" }),
            create(missing, { nativeID: "missing" })
          )
        );
      }
    },
    {
      id: "UIManager measures views by number",
      covers: all(
        "UIManager",
        "measure measureInWindow measureLayout measureLayoutRelativeToParent"
      ),
      run: () => {
        const U = R.UIManager,
          [root, first, , inner] = views(),
          nothing = () => {};
        const [x, y] = answer((done) => U.measureInWindow(root, done)),
          place = answer((done) => U.measureInWindow(first, done));
        return [
          answer((done) => U.measure(first, done)).slice(0, 4),
          [place[0] - x, place[1] - y, place[2], place[3]],
          answer((done) => U.measureLayout(inner, root, nothing, done)),
          answer((done) => U.measureLayoutRelativeToParent(inner, nothing, done))
        ];
      }
    },
    {
      id: "UIManager knows which view holds another",
      covers: ["UIManager.viewIsDescendantOf"],
      run: () => {
        const [root, first, second, inner] = views();
        const holds = (view: number, outer: number) =>
          answer((done) => R.UIManager.viewIsDescendantOf(view, outer, done));
        return [
          holds(first, root),
          holds(inner, root),
          holds(inner, second),
          holds(root, first),
          holds(first, first)
        ];
      }
    },
    {
      id: "UIManager knows its views by name",
      covers: ["UIManager.hasViewManagerConfig"],
      run: () =>
        ["RCTView", "AndroidTextInput", "Nowhere"].map((name) =>
          R.UIManager.hasViewManagerConfig(name)
        )
    },
    {
      id: "UIManager has no constants of the old architecture",
      covers: all(
        "UIManager",
        "getConstants getConstantsForViewManager getDefaultEventTypes"
      ),
      run: () => [
        R.UIManager.getConstants(),
        R.UIManager.getConstantsForViewManager("RCTView"),
        R.UIManager.getDefaultEventTypes()
      ]
    },
    {
      id: "UIManager finds the view at a place",
      covers: ["UIManager.findSubviewIn"],
      run: () => {
        const all = views();
        return [
          [35, 35],
          [40, 110],
          [250, 150]
        ].map((point) => {
          const [view, ...place] = answer((done) =>
            R.UIManager.findSubviewIn(all[0], point, (...found: any[]) =>
              done(...found)
            )
          );
          return [all.indexOf(view), place.slice(2)];
        });
      }
    },
    {
      id: "UIManager animates the next layout",
      covers: ["UIManager.configureNextLayoutAnimation"],
      run: () =>
        R.UIManager.configureNextLayoutAnimation(
          R.LayoutAnimation.create(10, "linear", "opacity"),
          () => {},
          () => {}
        ) ?? null
    },
    {
      id: "PanResponderInstance hands out its handlers",
      covers: ["getInteractionHandle", "panHandlers"].map(
        (name) => `PanResponderInstance.${name}`
      ),
      run: () => {
        const pan = R.PanResponder.create({});
        return [
          pan.getInteractionHandle() ?? null,
          Object.keys(pan.panHandlers).sort(),
          Object.values(pan.panHandlers).every((value) => typeof value === "function")
        ];
      }
    },
    {
      id: "TextInput.State follows the focus",
      covers: ["TextInput.State", "HostInstance.focus", "HostInstance.blur"],
      run: () => {
        const { first } = trees().TextInput,
          S = R.TextInput.State,
          seen: any[] = [];
        const look = () => {
          const input = S.currentlyFocusedInput();
          seen.push(input === first ? "first" : input ? "other" : null);
        };
        // Another case may have left the focus on its field.
        S.blurTextInput(S.currentlyFocusedInput() ?? first);
        look();
        S.focusTextInput(first);
        look();
        S.blurTextInput(first);
        look();
        first.focus();
        look();
        first.blur();
        look();
        return seen;
      }
    }
  ];
}
