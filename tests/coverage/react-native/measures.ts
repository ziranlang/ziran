import { wait, type Case } from "./case.ts";
import { eventMethods, exerciseEvent } from "./synthetic.ts";

/* What only the host knows and tells: the lines of a text, the contents of a field, the
 * place of a view and the way of a drawer. */
export type Told = "lines" | "contents" | "scrolled" | "place";
export type Page = {
  /** Let the host tell the view named "own" of something. */
  tell: (what: Told) => void;
  /** Open or close the drawer as a finger or its reference does, up to the end. */
  move: (open: boolean, ref: any) => Promise<void>;
  /** The drawer that is open now. */
  drawer: () => { side: string; width: number; ground: any; ids: string[] } | null;
  close: () => void;
};
export type Host = (element: any) => Promise<Page>;

const line = "text x y width height descender capHeight ascender xHeight".split(" ");

export function measureCases(R: any, create: any, mount: Host): Case[] {
  const told = (name: string, handler: string, what: Told, more: any = {}): Case => ({
    id: `${name} ${handler}`,
    covers: [`${name}Props.${handler}`],
    run: async () => {
      const log: any[] = [];
      const listen = (event: any) => {
        const { target, timestamp, ...payload } = event.nativeEvent;
        log.push([payload, typeof target, typeof timestamp, exerciseEvent(event)]);
      };
      const props = { nativeID: "own", [handler]: listen, ...more };
      const page = await mount(create(R[name], props));
      page.tell(what);
      page.close();
      return log;
    }
  });
  const covering = (item: Case, ...covers: string[]): Case => ({
    ...item,
    covers: [...item.covers, ...covers]
  });
  const box = () => create(R.View, {});
  const drawer = (props: any) =>
    create(R.DrawerLayoutAndroid, {
      renderNavigationView: () => create(R.View, { nativeID: "panel" }),
      ...props
    });
  const opened = async (props: any) => {
    const ref: any = { current: null };
    const page = await mount(drawer({ ref, ...props }));
    try {
      if (props.drawerLockMode !== "locked-open") {
        await page.move(true, ref.current);
      } else {
        await wait(500);
      }
      return page.drawer();
    } finally {
      page.close();
    }
  };
  return [
    covering(
      told("Text", "onTextLayout", "lines", { children: "words" }),
      ...eventMethods("TextLayoutEvent"),
      "TextLayoutEvent.nativeEvent",
      ...line.map((name) => `TextLayoutLine.${name}`)
    ),
    covering(
      told("TextInput", "onContentSizeChange", "contents", { multiline: true }),
      ...eventMethods("TextInputContentSizeChangeEvent"),
      "TextInputContentSizeChangeEvent.nativeEvent"
    ),
    told("TextInput", "onScroll", "scrolled", { multiline: true }),
    told("Text", "onLayout", "place", { children: "words" }),
    told("TouchableOpacity", "onLayout", "place", { children: box() }),
    told("TouchableHighlight", "onLayout", "place", { children: box() }),
    told("TouchableNativeFeedback", "onLayout", "place", { children: box() }),
    told("TouchableWithoutFeedback", "onLayout", "place", { children: box() }),
    {
      id: "DrawerLayoutAndroid panel",
      covers: [
        "DrawerLayoutAndroidProps.drawerPosition",
        "DrawerLayoutAndroidProps.drawerWidth",
        "DrawerLayoutAndroidProps.drawerBackgroundColor",
        "DrawerLayoutAndroidProps.drawerLockMode",
        "DrawerLayoutAndroidProps.renderNavigationView"
      ],
      run: async () => [
        await opened({ drawerWidth: 210, drawerBackgroundColor: "#2374ac" }),
        await opened({ drawerWidth: 180, drawerPosition: "right" }),
        await opened({ drawerWidth: 190, drawerLockMode: "locked-open" })
      ]
    },
    {
      id: "DrawerLayoutAndroid closes the keyboard",
      covers: ["DrawerLayoutAndroidProps.keyboardDismissMode"],
      run: async () => {
        const seen: any[] = [],
          { State } = R.TextInput;
        for (const keyboardDismissMode of ["none", "on-drag"]) {
          const ref: any = { current: null },
            field: any = { current: null };
          const page = await mount(
            drawer({
              ref,
              keyboardDismissMode,
              drawerWidth: 150,
              children: create(R.TextInput, { ref: field })
            })
          );
          State.focusTextInput(field.current);
          await page.move(true, ref.current);
          seen.push(State.currentlyFocusedInput() === field.current);
          State.blurTextInput(field.current);
          page.close();
        }
        return seen;
      }
    },
    {
      id: "DrawerLayoutAndroid events",
      covers: [
        "DrawerLayoutAndroidProps.onDrawerOpen",
        "DrawerLayoutAndroidProps.onDrawerClose",
        "DrawerLayoutAndroidProps.onDrawerSlide",
        "DrawerLayoutAndroidProps.onDrawerStateChanged",
        ...["", "Instance"].flatMap((end) => [
          `DrawerLayoutAndroid${end}.openDrawer`,
          `DrawerLayoutAndroid${end}.closeDrawer`
        ]),
        ...eventMethods("DrawerSlideEvent"),
        "DrawerSlideEvent.nativeEvent"
      ],
      run: async () => {
        const log: any[] = [],
          ref: any = { current: null };
        let slid = false;
        const page = await mount(
          drawer({
            ref,
            nativeID: "own",
            drawerWidth: 200,
            onDrawerOpen: () => log.push("open"),
            onDrawerClose: () => log.push("close"),
            onDrawerStateChanged: (state: string) => {
              slid = false;
              log.push(state);
            },
            onDrawerSlide: (event: any) => {
              // How many steps the way has is up to the screen.
              if (!slid) {
                slid = true;
                const { offset } = event.nativeEvent;
                log.push([offset >= 0 && offset <= 1, exerciseEvent(event)]);
              }
            }
          })
        );
        await page.move(true, ref.current);
        await page.move(false, ref.current);
        page.close();
        await wait(0);
        return log;
      }
    }
  ];
}
