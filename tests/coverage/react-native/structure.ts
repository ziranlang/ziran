import { wait, type Case } from "./case.ts";

/* What programs reach through a reference, a context or a component made by name. MOUNT
 * is the page of lists.ts. */
export function structureCases(
  R: any,
  create: any,
  mount: any,
  useContext: (context: any) => any,
  /** The error that ends the page of RUN, or what it gives. */
  broken = async (run: () => Promise<any>): Promise<any> => {
    try {
      return await run();
    } catch (error: any) {
      return String(error.message);
    }
  }
): Case[] {
  const shown = async (draw: (turn: number) => any, act?: (page: any) => any) => {
    const page = await mount(draw);
    try {
      await wait(60);
      const said = await act?.(page);
      return [page.ids(), said ?? null];
    } finally {
      page.close();
    }
  };
  const inner = (id = "inner") => create(R.View, { nativeID: id, key: id });
  const named = (id: string, covers: string[], component: () => any): Case => ({
    id,
    covers,
    run: () => shown(() => create(component(), { nativeID: "own" }, inner()))
  });
  /** What components inside ELEMENTS read from the context of KIND. */
  const contexts = async (kind: () => any, wrap: (reader: any) => any) => {
    const seen: any[] = [];
    const Reader = () => {
      const value = useContext(kind());
      seen.push(typeof value === "number" ? "number" : value);
      return null;
    };
    await shown(() => wrap(create(Reader, { key: "reader" })));
    return seen[0];
  };
  let native: any;
  const made: Record<string, any> = {};
  const rows = [3, 4, 5];
  const virtual = {
    data: rows,
    getItem: (data: any[], index: number) => data[index],
    getItemCount: (data: any[]) => data.length,
    keyExtractor: (item: any) => `k${item}`,
    renderItem: ({ item }: any) => inner(`row ${item}`)
  };
  const instance = (name: string) => [name, `${name}Instance`];
  return [
    named(
      "unstable_NativeView shows its children",
      ["unstable_NativeView"],
      () => R.unstable_NativeView
    ),
    {
      // These are classes in React Native, so a reference knows the properties.
      id: "References of class components know their properties",
      covers: ["Button", "KeyboardAvoidingView", "RefreshControl", "StatusBar"].map(
        (name) => `${name}Instance`
      ),
      run: async () => {
        const refs: Record<string, any> = {};
        const ref = (name: string) => (node: any) => {
          refs[name] = node ?? refs[name];
        };
        const read = () => [
          typeof refs.Button.props.onPress,
          refs.KeyboardAvoidingView.props.behavior,
          refs.KeyboardAvoidingView.props.keyboardVerticalOffset,
          refs.RefreshControl.props.refreshing,
          refs.RefreshControl.props.progressViewOffset,
          refs.StatusBar.props.barStyle
        ];
        const seen: any[] = [];
        await shown(
          () => [
            create(R.Button, {
              key: "a",
              ref: ref("Button"),
              title: "go",
              onPress() {}
            }),
            create(R.KeyboardAvoidingView, {
              key: "b",
              ref: ref("KeyboardAvoidingView"),
              behavior: "padding"
            }),
            create(R.ScrollView, {
              key: "c",
              refreshControl: create(R.RefreshControl, {
                ref: ref("RefreshControl"),
                refreshing: true,
                progressViewOffset: 7
              })
            }),
            create(R.StatusBar, {
              key: "d",
              ref: ref("StatusBar"),
              barStyle: "dark-content"
            })
          ],
          () => {
            for (const [name, node] of Object.entries(refs)) {
              seen.push([name, typeof node, typeof node?.props]);
            }
            seen.push(read());
          }
        );
        return seen;
      }
    },
    named("SafeAreaView shows its children", ["SafeAreaView"], () => R.SafeAreaView),
    {
      id: "requireNativeComponent makes a component by its name",
      covers: ["requireNativeComponent"],
      run: () =>
        broken(() => {
          native ??= R.requireNativeComponent("RCTActivityIndicatorView");
          return shown(() => create(native, { nativeID: "own" }));
        })
    },
    {
      id: "codegenNativeComponent makes a component by its name",
      covers: ["codegenNativeComponent"],
      run: async () => {
        const make = (name: string, options?: any) =>
          broken(() =>
            shown(() =>
              create(
                (made[name + JSON.stringify(options)] ??= R.codegenNativeComponent(
                  name,
                  options
                )),
                { nativeID: "own" }
              )
            )
          );
        return [
          await make("NowhereView", { paperComponentName: "RCTModalHostView" }),
          await make("NowhereView", { paperComponentNameDeprecated: "NowhereOther" })
        ];
      }
    },
    {
      id: "experimental_LayoutConformance shows its children",
      covers: [
        "experimental_LayoutConformance",
        "LayoutConformanceProps.children",
        "LayoutConformanceProps.mode"
      ],
      run: async () => {
        const seen: any[] = [];
        for (const mode of ["strict", "compatibility"]) {
          seen.push(
            await shown(() =>
              create(R.experimental_LayoutConformance, { mode }, inner())
            )
          );
        }
        return seen;
      }
    },
    {
      id: "The contexts of React Native",
      covers: ["RootTagContext", "ScrollView.Context", "unstable_TextAncestorContext"],
      run: async () => [
        await contexts(
          () => R.RootTagContext,
          (reader) => create(R.View, {}, reader)
        ),
        await contexts(
          () => R.ScrollView.Context,
          (reader) => create(R.View, {}, reader)
        ),
        await contexts(
          () => R.ScrollView.Context,
          (reader) => create(R.ScrollView, {}, reader)
        ),
        await contexts(
          () => R.ScrollView.Context,
          (reader) => create(R.ScrollView, { horizontal: true }, reader)
        ),
        await contexts(
          () => R.unstable_TextAncestorContext,
          (reader) => create(R.View, {}, reader)
        ),
        await contexts(
          () => R.unstable_TextAncestorContext,
          (reader) => create(R.Text, {}, reader)
        )
      ]
    },
    {
      id: "VirtualizedList reads its rows through getItem",
      covers: [...instance("VirtualizedList"), "VirtualizedListProps"],
      run: () => {
        const ref: any = { current: null };
        return shown(
          () => create(R.VirtualizedList, { ...virtual, ref }),
          () =>
            ["scrollToEnd", "scrollToIndex", "scrollToItem", "scrollToOffset"].map(
              (name) => typeof ref.current[name]
            )
        );
      }
    },
    {
      id: "VirtualizedSectionList reads its rows through getItem",
      covers: [...instance("VirtualizedSectionList"), "VirtualizedSectionListProps"],
      run: () => {
        const ref: any = { current: null };
        return shown(
          () =>
            create(R.VirtualizedSectionList, {
              ...virtual,
              ref,
              data: undefined,
              sections: [
                { key: "a", data: [3, 4] },
                { key: "b", data: [5] }
              ],
              renderSectionHeader: ({ section }: any) => inner(`head ${section.key}`),
              stickySectionHeadersEnabled: false
            }),
          () => typeof ref.current.scrollToLocation
        );
      }
    },
    {
      id: "SectionList keeps its properties at its reference",
      covers: ["SectionList.props", "SectionListInstance.props"],
      run: () => {
        const ref: any = { current: null };
        return shown(
          () =>
            create(R.SectionList, {
              ref,
              sections: [{ key: "a", data: rows }],
              renderItem: ({ item }: any) => inner(`row ${item}`),
              keyExtractor: (item: any) => `k${item}`,
              initialNumToRender: 7
            }),
          () => [ref.current.props.initialNumToRender, ref.current.props.sections]
        );
      }
    },
    {
      id: "setNativeProps of ImageBackground moves its box",
      covers: [
        "ImageBackground.setNativeProps",
        "ImageBackgroundInstance.setNativeProps"
      ],
      run: () => {
        const ref: any = { current: null };
        return shown(
          () => create(R.ImageBackground, { ref, source: { uri: "a.png" } }, inner()),
          (page) => {
            const before = page.marks().spaced;
            ref.current.setNativeProps({ style: { marginTop: 7 } });
            return [before, page.marks().spaced];
          }
        );
      }
    },
    ...["Image", "ImageBackground"].map((name) => ({
      id: `${name} refuses properties that exclude each other`,
      covers: ["defaultSource", "loadingIndicatorSource"].map(
        (property) => `${name}Props.${property}`
      ),
      run: async () => {
        const source = { uri: "a.png" },
          other = { uri: "b.png" };
        const seen: any[] = [];
        for (const props of [
          { source, defaultSource: other },
          { source, loadingIndicatorSource: other },
          { source, defaultSource: other, loadingIndicatorSource: other }
        ]) {
          seen.push(
            await broken(() =>
              shown(() => create(R[name], { nativeID: "own", ...props }))
            )
          );
        }
        return seen;
      }
    })),
    {
      id: "The views of a virtual collection",
      covers: [
        "unstable_VirtualColumn",
        "unstable_VirtualRow",
        "unstable_createVirtualCollectionView",
        "unstable_VirtualCollection.at",
        "unstable_VirtualCollection.size",
        "unstable_VirtualItem",
        "unstable_VirtualCollectionLayoutComponent",
        "unstable_VirtualCollectionViewComponent"
      ],
      run: async () => {
        const items = [31, 32, 33].map((number) => ({ id: `item ${number}` }));
        const collection = {
          size: items.length,
          at: (index: number) => items[index],
          [Symbol.iterator]: () => items[Symbol.iterator]()
        };
        const own = R.unstable_createVirtualCollectionView(
          ({ children }: any) => create(R.View, { nativeID: "own layout" }, children),
          R.unstable_VirtualColumnGenerator
        );
        const seen: any[] = [];
        for (const component of [
          R.unstable_VirtualColumn,
          R.unstable_VirtualRow,
          own
        ]) {
          const keys: any[] = [];
          seen.push(
            await shown(() =>
              create(component, {
                items: collection,
                itemToKey: (item: any) => `key ${item.id}`,
                children: (item: any, key: string) => {
                  keys.push(key);
                  return inner(item.id);
                }
              })
            ),
            [...new Set(keys)]
          );
        }
        return seen;
      }
    },
    {
      id: "Button tells of an accessibility action",
      covers: ["ButtonProps.onAccessibilityAction"],
      run: async () => {
        const told: any[] = [];
        const onAccessibilityAction = (event: any) =>
          told.push(event.nativeEvent.actionName);
        const props = {
          title: "go",
          accessibilityActions: [{ name: "activate" }],
          onAccessibilityAction
        };
        const page = await mount(() => create(R.Button, { testID: "own", ...props }));
        page.perform("activate");
        page.close();
        return told;
      }
    },
    {
      id: "Image refuses children",
      covers: ["ImageProps.children", "ImagePropsBase.children"],
      run: () =>
        broken(() =>
          shown(() => create(R.Image, { source: { uri: "a.png" } }, inner()))
        )
    },
    {
      id: "Keyboard.scheduleLayoutAnimation asks for the next layout",
      covers: [
        "Keyboard.scheduleLayoutAnimation",
        "LayoutAnimationAnim.duration",
        "LayoutAnimationAnim.type"
      ],
      run: () => {
        const own = R.LayoutAnimation.configureNext,
          seen: any[] = [];
        R.LayoutAnimation.configureNext = (config: any) => seen.push(config);
        try {
          for (const [duration, easing] of [
            [250, "easeIn"],
            [120, "keyboard"],
            [90, undefined],
            [70, "nonsense"],
            [0, "linear"]
          ]) {
            R.Keyboard.scheduleLayoutAnimation({ duration, easing });
          }
          return seen;
        } finally {
          R.LayoutAnimation.configureNext = own;
        }
      }
    }
  ];
}
