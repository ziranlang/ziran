import { fails, wait, type Case } from "./case.ts";

/* Commands to a list or a scroll view, read from where its contents stand afterwards.
 * Each stands in a box of 100 by 100, and its 40 rows are 50 long. */
export type Place = (view: any) => { x: number; y: number };

const rows = Array.from({ length: 40 }, (_, i) => `row ${i}`);
const box = { position: "absolute", top: 0, left: 0, width: 100, height: 100 };
const layout = (_: any, index: number) => ({ length: 50, offset: 50 * index, index });
const long = { height: 2000 },
  wide = { width: 2000, height: 90 };
const lists = ["FlatList", "SectionList"];

export function scrollers(R: any, create: any, refs: Record<string, any>) {
  const row = () => create(R.View, { style: { width: 50, height: 50 } });
  const keep = (name: string) => ({
    ref: (node: any) => {
      refs[name] = node;
    },
    style: box
  });
  const shared = {
    renderItem: row,
    keyExtractor: (item: any) => item,
    getItemLayout: layout
  };
  return create(
    R.View,
    { style: { ...box, overflow: "hidden" } },
    create(
      R.ScrollView,
      {
        ...keep("ScrollView"),
        contentContainerStyle: { ...long, width: 90 },
        onContentSizeChange: (width: number, height: number) => {
          (refs.contents ??= []).push([width, height]);
        }
      },
      create(
        R.View,
        { style: long },
        create(R.View, {
          ref: (node: any) => {
            refs.field = node;
          },
          style: { position: "absolute", top: 300, left: 0, width: 50, height: 40 }
        })
      )
    ),
    create(
      R.ScrollView,
      { ...keep("across"), horizontal: true, contentContainerStyle: wide },
      create(R.View, { style: wide })
    ),
    create(
      R.ScrollView,
      { ...keep("virtual"), contentContainerStyle: long },
      create(
        R.View,
        { style: long },
        ...[0, 50].map((top, i) =>
          create(R.unstable_VirtualView, {
            key: top,
            nativeID: `virtual ${top}`,
            style: { position: "absolute", top, left: 0, width: 80, height: 50 },
            onModeChange: (event: any) => {
              (refs.modes ??= [[], []])[i].push(event);
            }
          })
        )
      )
    ),
    create(R.FlatList, {
      ...shared,
      ...keep("FlatList"),
      data: rows,
      contentContainerStyle: long
    }),
    create(R.SectionList, {
      ...shared,
      ...keep("SectionList"),
      sections: [
        { key: "a", data: rows.slice(0, 18) },
        { key: "b", data: rows.slice(20, 38) }
      ],
      viewabilityConfig: { itemVisiblePercentThreshold: 60, minimumViewTime: 1 },
      onViewableItemsChanged: (info: any) => {
        (refs.shown ??= []).push(info);
      },
      onEndReachedThreshold: 1,
      onEndReached: (info: any) => {
        (refs.ends ??= []).push(info);
      },
      contentContainerStyle: long
    })
  );
}

const both = (name: string, member: string) => [
  `${name}.${member}`,
  `${name}Instance.${member}`
];
const still = { animated: false };

/** REFS holds the references of scrollers(). PLACE reads a view of the host. */
export function methodCases(
  refs: () => any,
  place: Place,
  height: () => number,
  library: () => any
): Case[] {
  const view = (name: string) => {
    const ref = refs()[name];
    return lists.includes(name) ? ref.getScrollResponder().getNativeScrollRef() : ref;
  };
  const moved = async (name: string, act: (ref: any) => any) => {
    const ref = refs()[name];
    if (!ref) {
      throw Error(`No reference of ${name}`);
    }
    const result = act(ref) ?? "none";
    await wait(150);
    // Some of these always glide to their place.
    let at = place(view(name));
    for (let i = 0; i < 40; i++) {
      const before = at;
      await wait(60);
      at = place(view(name));
      if (at.x === before.x && at.y === before.y) {
        break;
      }
    }
    return [result, at.x, at.y];
  };
  const scroll = (
    name: string,
    member: string,
    covers: string[],
    ...acts: ((ref: any) => any)[]
  ): Case => ({
    id: `${name} ${member} moves the contents`,
    covers,
    run: async () => {
      const places: any[] = [];
      for (const act of acts) {
        places.push(await moved(name, act));
      }
      return places;
    }
  });
  const responder = ["ScrollResponderType", "ScrollViewImperativeMethods"];
  const views = (name: string): Case[] => [
    {
      id: `${name} hands out its scroll view`,
      covers: [
        ...both(name, "getScrollResponder"),
        ...both(name, "getScrollableNode"),
        ...(name === "FlatList" ? both(name, "getNativeScrollRef") : [])
      ],
      run: () => {
        const ref = refs()[name],
          found = ref.getScrollResponder(),
          own = found.getNativeScrollRef();
        return [
          typeof found.scrollTo,
          typeof found.scrollToEnd,
          typeof ref.getScrollableNode(),
          ref.getScrollableNode() === found.getScrollableNode(),
          name === "FlatList" ? ref.getNativeScrollRef() === own : "none",
          own.nodeType,
          own.isConnected
        ];
      }
    },
    {
      id: `${name} takes native properties`,
      covers: both(name, "setNativeProps"),
      run: async () => {
        const widths: number[] = [];
        for (const width of [70, 100]) {
          refs()[name].setNativeProps({ style: { width } });
          await wait(100);
          widths.push(view(name).getBoundingClientRect().width);
        }
        return widths;
      }
    }
  ];
  const quiet = (name: string, member: string, covers: string[]): Case =>
    scroll(name, member, covers, (ref) => ref[member]());
  return [
    scroll(
      "ScrollView",
      "scrollTo",
      [
        "ScrollViewInstance.scrollTo",
        ...responder.map((type) => `${type}.scrollTo`),
        "ScrollViewScrollToOptions.x",
        "ScrollViewScrollToOptions.y",
        "ScrollViewScrollToOptions.animated"
      ],
      (ref) => ref.scrollTo({ y: 130, ...still }),
      (ref) => ref.scrollTo({ x: 40, y: 60, ...still }),
      (ref) => ref.scrollTo({ y: 99999, ...still }),
      (ref) => ref.scrollTo(-20, undefined, false),
      (ref) => ref.getScrollResponder().scrollTo({ y: 30, ...still }),
      (ref) => ref.scrollTo({ ...still })
    ),
    scroll(
      "across",
      "scrollTo",
      ["ScrollViewInstance.scrollTo"],
      (ref) => ref.scrollTo({ x: 130, ...still }),
      (ref) => ref.scrollTo({ x: 0, y: 40, ...still })
    ),
    scroll(
      "ScrollView",
      "scrollToEnd",
      [
        "ScrollViewInstance.scrollToEnd",
        ...responder.map((type) => `${type}.scrollToEnd`)
      ],
      (ref) => ref.scrollToEnd(still),
      (ref) => ref.scrollTo({ y: 0, ...still })
    ),
    scroll(
      "across",
      "scrollToEnd",
      ["ScrollViewInstance.scrollToEnd"],
      (ref) => ref.scrollToEnd(still),
      (ref) => ref.scrollTo({ x: 0, ...still })
    ),
    scroll(
      "ScrollView",
      "scrollResponderScrollNativeHandleToKeyboard",
      ["ScrollViewInstance", ...responder].map(
        (type) => `${type}.scrollResponderScrollNativeHandleToKeyboard`
      ),
      // Without a keyboard the window ends below. Its height is taken back here.
      (ref) =>
        ref.scrollResponderScrollNativeHandleToKeyboard(
          refs().field,
          height() + 25,
          false
        ),
      (ref) => ref.scrollResponderScrollNativeHandleToKeyboard(refs().field, 0, true),
      (ref) => ref.scrollTo({ y: 0, ...still })
    ),
    {
      id: "Only iOS zooms a ScrollView",
      covers: ["ScrollViewInstance", ...responder].map(
        (type) => `${type}.scrollResponderZoomTo`
      ),
      run: () =>
        fails(() =>
          refs().ScrollView.scrollResponderZoomTo({ x: 0, y: 0, width: 9, height: 9 })
        )
    },
    scroll(
      "ScrollView",
      "commands by number",
      ["UIManager.dispatchViewManagerCommand"],
      (ref) => {
        const tag = ref.getScrollableNode();
        library().UIManager.dispatchViewManagerCommand(tag, "scrollTo", [0, 70, false]);
      },
      (ref) => {
        const tag = ref.getScrollableNode();
        library().UIManager.dispatchViewManagerCommand(tag, "scrollToEnd", [false]);
      },
      (ref) => ref.scrollTo({ y: 0, ...still }),
      () =>
        fails(() =>
          library().UIManager.dispatchViewManagerCommand(null, "scrollTo", [])
        )
    ),
    scroll(
      "ScrollView",
      "commands by name",
      ["codegenNativeCommands"],
      (ref) => {
        const commands = library().codegenNativeCommands({
          supportedCommands: ["scrollTo", "scrollToEnd"]
        });
        commands.scrollTo(ref.getNativeScrollRef(), 0, 60, false);
        return Object.keys(commands);
      },
      (ref) => ref.scrollTo({ y: 0, ...still })
    ),
    {
      id: "ScrollView tells of the size of its contents",
      covers: ["ScrollViewProps.onContentSizeChange"],
      run: async () => {
        for (let i = 0; i < 100 && !refs().contents; i++) {
          await wait(20);
        }
        return refs().contents;
      }
    },
    {
      id: "SectionList tells which rows are in sight",
      covers: ["ListViewToken"],
      run: async () => {
        const seen: any[] = [];
        const token = ({ item, key, index, isViewable, section }: any) => [
          typeof item === "object" ? item.key : item,
          typeof key === "object" ? key.key : key,
          index,
          isViewable,
          section.key
        ];
        for (const y of [100, 860, 0]) {
          view("SectionList").scrollTo({ y, ...still });
          await wait(300);
          const { viewableItems, changed } = refs().shown.at(-1);
          seen.push([viewableItems.map(token), changed.map(token)]);
        }
        return seen;
      }
    },
    {
      id: "SectionList tells of its end",
      covers: ["SectionListProps.onEndReached"],
      run: async () => {
        const list = () => view("SectionList"),
          seen: any[] = [];
        for (const y of [0, 900, 1900, 0]) {
          list().scrollTo({ y, ...still });
          await wait(300);
          seen.push(refs().ends?.length ?? 0);
        }
        return [seen, refs().ends];
      }
    },
    {
      id: "unstable_VirtualView tells how near it is",
      covers: [
        "unstable_VirtualView",
        ...["mode", "renderState", "target"].map((name) => `ModeChangeEvent.${name}`),
        ...["initial", "next"].map(
          (name) => `unstable_VirtualCollectionGenerator.${name}`
        )
      ],
      run: async () => {
        for (const y of [1500, 300, 0, 1500, 0]) {
          await moved("virtual", (ref) => ref.scrollTo({ y, ...still }));
        }
        const [first, second] = refs().modes;
        const { initial, next } = library().unstable_VirtualColumnGenerator;
        // Seven items of the first guess fill the window.
        const guess = initial.spacerStyle(initial.itemCount).height / height();
        const plan = next(second.at(-1));
        return [
          ...[first, second].map((events) =>
            events.map(({ target, ...event }: any) => [event, target.nodeType])
          ),
          [initial.itemCount, Math.round(guess * 100) / 100],
          [plan.itemCount, plan.spacerStyle(3)]
        ];
      }
    },
    {
      id: "The scroll view around a view",
      covers: ["unstable_getScrollParent"],
      run: () => {
        const parent = library().unstable_getScrollParent,
          { ScrollView, across, field } = refs(),
          own = ScrollView.getNativeScrollRef(),
          name = (found: any) =>
            found === null ? "none" : found === own ? "own" : "other";
        return [
          name(parent(field)),
          name(parent(own)),
          name(parent(across.getNativeScrollRef())),
          name(parent(own.parentElement)),
          name(parent(null))
        ];
      }
    },
    quiet("ScrollView", "flashScrollIndicators", [
      "ScrollViewInstance.flashScrollIndicators",
      ...responder.map((type) => `${type}.flashScrollIndicators`)
    ]),
    scroll(
      "FlatList",
      "scrollToOffset",
      both("FlatList", "scrollToOffset"),
      (ref) => ref.scrollToOffset({ offset: 120, ...still }),
      (ref) => ref.scrollToOffset({ offset: 0, ...still })
    ),
    scroll(
      "FlatList",
      "scrollToIndex",
      both("FlatList", "scrollToIndex"),
      (ref) => ref.scrollToIndex({ index: 6, ...still }),
      (ref) => ref.scrollToIndex({ index: 6, viewOffset: 20, ...still }),
      (ref) => ref.scrollToIndex({ index: 0, ...still })
    ),
    scroll(
      "FlatList",
      "scrollToItem",
      both("FlatList", "scrollToItem"),
      (ref) => ref.scrollToItem({ item: "row 9", ...still }),
      (ref) => ref.scrollToItem({ item: "no such row", ...still }),
      (ref) => ref.scrollToItem({ item: "row 0", ...still })
    ),
    scroll(
      "FlatList",
      "scrollToEnd",
      both("FlatList", "scrollToEnd"),
      (ref) => ref.scrollToEnd(still),
      (ref) => ref.scrollToOffset({ offset: 0, ...still })
    ),
    scroll(
      "SectionList",
      "scrollToLocation",
      both("SectionList", "scrollToLocation"),
      (ref) => ref.scrollToLocation({ sectionIndex: 0, itemIndex: 5, ...still }),
      (ref) => ref.scrollToLocation({ sectionIndex: 1, itemIndex: 2, ...still }),
      (ref) =>
        ref.scrollToLocation({
          sectionIndex: 1,
          itemIndex: 2,
          viewOffset: 9,
          ...still
        }),
      (ref) => ref.scrollToLocation({ sectionIndex: 0, itemIndex: 0, ...still })
    ),
    ...lists.flatMap((name) => [
      ...views(name),
      quiet(name, "flashScrollIndicators", both(name, "flashScrollIndicators")),
      quiet(name, "recordInteraction", both(name, "recordInteraction"))
    ])
  ];
}
