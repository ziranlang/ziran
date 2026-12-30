import { wait, type Case } from "./case.ts";

/* Lists as they are first drawn, their separators, and what a pull does. Both sides give
 * a flat view of the mounted page, so that the cases compare the same facts. */
export type Page = {
  /** The named elements, in order. */
  ids: () => string[];
  /** Whether a scroll view runs sideways, a view is mirrored, or has the test's margin. */
  marks: () => { across: boolean; turned: boolean; spaced: number };
  /** How far the contents fade at both ends of the first scroll view. */
  fades: () => number[];
  /** What the refresh control shows, and a pull that lets go. */
  refresh: () => { refreshing: boolean; offset: number };
  pull: () => void;
  /** Do an action of the first view that offers any to a screen reader. */
  perform: (action: string) => void;
  close: () => void;
};
/** Mounts what DRAW returns. TURN draws it again with the next number. */
export type Mount = (
  draw: (turn: number) => any
) => Promise<Page & { turn: () => void }>;

const letters = ["a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l"];
const sections = [
  { title: "one", key: "one", data: ["a", "b", "c"] },
  { title: "two", key: "two", data: ["d"] }
];
const lists = ["FlatList", "VirtualizedList", "SectionList"];

const opaque = {
  getItem: (data: any, i: number) => data[i],
  getItemCount: (data: any) => data.length
};

export function listCases(
  R: any,
  create: any,
  mount: Mount,
  { useState, useEffect }: any
): Case[] {
  const named = (id: string, children?: any) =>
    create(R.View, { nativeID: id }, children);
  const item = ({ item }: any) => named(`row-${item}`);
  const base = (name: string): any =>
    name === "SectionList"
      ? { sections, renderItem: item, keyExtractor: (x: any) => x }
      : {
          data: letters,
          renderItem: item,
          keyExtractor: (x: any) => x,
          ...(name === "VirtualizedList" ? opaque : {})
        };
  const drawn = async (name: string, props: any) => {
    const page = await mount(() => create(R[name], { ...base(name), ...props }));
    try {
      const { across, turned, spaced } = page.marks();
      return [page.ids(), across, turned, spaced];
    } finally {
      page.close();
    }
  };
  const layout = (_: any, index: number) => ({ length: 20, offset: 20 * index, index });
  const flat = (id: string, covers: string[], props: any): Case => ({
    id: `FlatList ${id}`,
    covers: covers.map((key) => `FlatListProps.${key}`),
    run: () => drawn("FlatList", props)
  });

  return [
    flat("rows", ["data", "renderItem"], {}),
    flat("first rows", ["initialNumToRender"], { initialNumToRender: 3 }),
    flat("sideways", ["horizontal"], { horizontal: true, initialNumToRender: 2 }),
    flat("mirrored", ["inverted"], { inverted: true, initialNumToRender: 2 }),
    flat("columns", ["numColumns", "columnWrapperStyle"], {
      numColumns: 3,
      initialNumToRender: 2,
      columnWrapperStyle: { marginTop: 7 }
    }),
    flat("start", ["initialScrollIndex", "getItemLayout"], {
      initialScrollIndex: 5,
      initialNumToRender: 3,
      getItemLayout: layout
    }),
    {
      id: "FlatList keys",
      covers: ["FlatListProps.keyExtractor"],
      run: async () => {
        const asked = new Set<string>();
        await drawn("FlatList", {
          initialNumToRender: 3,
          keyExtractor: (x: any, i: number) => {
            asked.add(`${x}${i}`);
            return x;
          }
        });
        return [...asked].sort().slice(0, 3);
      }
    },
    ...["FlatList", "SectionList"].map((name) => ({
      id: `${name} extra data`,
      covers: [`${name}Props.extraData`],
      run: async () => {
        const drawnAgain: boolean[] = [];
        for (const follows of [false, true]) {
          let calls = 0;
          const props = {
            ...base(name),
            initialNumToRender: 2,
            renderItem: (info: any) => {
              calls++;
              return item(info);
            }
          };
          const page = await mount((turn) =>
            create(R[name], { ...props, extraData: follows ? turn : 0 })
          );
          page.ids();
          calls = 0;
          page.turn();
          await wait(50);
          page.ids();
          drawnAgain.push(calls > 0);
          page.close();
        }
        return drawnAgain;
      }
    })),
    {
      id: "SectionList rows",
      covers: ["SectionListProps.sections", "SectionListProps.renderItem"],
      run: () =>
        drawn("SectionList", {
          renderSectionHeader: ({ section }: any) => named(`head-${section.title}`),
          renderSectionFooter: ({ section }: any) => named(`foot-${section.title}`)
        })
    },
    {
      id: "SectionList mirrored",
      covers: ["SectionListProps.inverted"],
      run: () => drawn("SectionList", { inverted: true })
    },
    {
      id: "SectionList first rows",
      covers: ["SectionListProps.initialNumToRender"],
      run: () => drawn("SectionList", { initialNumToRender: 3 })
    },
    {
      id: "SectionList separators",
      covers: [
        "SectionListRenderItemInfo.section",
        "SectionListProps.keyExtractor",
        "Separators"
      ],
      run: async () => {
        const result: any[] = [];
        for (const inverted of [false, true]) {
          const looks: Record<string, any> = {},
            rows: Record<string, any> = {},
            told: any[] = [];
          const line = (kind: string) => (look: any) => {
            const id = `${kind}-${look.leadingItem}-${look.trailingItem}`;
            looks[id] = [
              !!look.highlighted,
              look.leadingSection?.title,
              look.section.title,
              look.trailingSection?.title,
              look.note
            ];
            return named(id);
          };
          const Between = line("item"),
            Around = line("section");
          const page = await mount(() =>
            create(R.SectionList, {
              ...base("SectionList"),
              inverted,
              keyExtractor: (x: any, i: number) => `${x}${i}`,
              ItemSeparatorComponent: Between,
              SectionSeparatorComponent: Around,
              renderItem: (info: any) => {
                rows[info.item] = info.separators;
                told.push([info.item, info.index, info.section.title]);
                return item(info);
              }
            })
          );
          result.push(page.ids(), told.slice(0, 4), { ...looks });
          await wait(20);
          rows.b.highlight();
          await wait(50);
          page.ids();
          result.push({ ...looks });
          rows.b.unhighlight();
          rows.b.updateProps("leading", { note: "before" });
          rows.b.updateProps("trailing", { note: "after" });
          rows.a.updateProps("leading", { note: "first" });
          await wait(50);
          page.ids();
          result.push({ ...looks });
          page.close();
        }
        return result;
      }
    },
    ...lists.map((name) => ({
      id: `${name} fades its ends`,
      covers: [`${name}Props.fadingEdgeLength`],
      run: async () => {
        const seen: any[] = [];
        for (const fadingEdgeLength of [15, { start: 4, end: 9 }, undefined]) {
          const page = await mount(() =>
            create(R[name], { ...base(name), fadingEdgeLength })
          );
          page.ids();
          seen.push(page.fades());
          page.close();
        }
        return seen;
      }
    })),
    ...[...lists, "ScrollView"].map((name) => ({
      id: `${name} pull to refresh`,
      covers: [
        "RefreshControlProps.onRefresh",
        "RefreshControlProps.refreshing",
        "RefreshControlProps.progressViewOffset",
        "ScrollViewProps.refreshControl"
      ],
      run: async () => {
        const result: any[] = [];
        for (const own of name === "ScrollView" ? [true] : [false, true]) {
          for (const refreshing of [true, false]) {
            let calls = 0;
            const props = {
              refreshing,
              onRefresh: () => {
                calls++;
              },
              progressViewOffset: 20
            };
            const page = await mount(() =>
              create(R[name], {
                ...(name === "ScrollView" ? {} : base(name)),
                ...(own ? { refreshControl: create(R.RefreshControl, props) } : props)
              })
            );
            await wait(20);
            const ids = page.ids();
            if (!refreshing) {
              page.pull();
              await wait(260);
            }
            result.push([ids, page.refresh(), calls]);
            page.close();
          }
        }
        return result;
      }
    })),
    ...["ScrollView", ...lists].map((name) => ({
      id: `${name} own sticky header`,
      covers: [
        "StickyHeaderComponent",
        "invertStickyHeaders",
        "stickyHeaderHiddenOnScroll"
      ].map((key) => `ScrollViewProps.${key}`),
      run: async () => {
        const seen: any[] = [];
        for (const more of [
          {},
          { invertStickyHeaders: false, stickyHeaderHiddenOnScroll: true },
          { stickyHeaderHiddenOnScroll: false }
        ]) {
          const told: any[] = [],
            headers: Record<string, any> = {};
          const Header = (props: any) => {
            const place = Object.keys(headers).length;
            const [name] = useState(() => `head-${place}`);
            headers[name] = props;
            useEffect(() => {
              props.ref({ setNextHeaderY: (y: number) => told.push([name, y]) });
              return () => props.ref(null);
            }, []);
            return named(name, props.children);
          };
          const props =
            name === "ScrollView"
              ? { children: ["a", "b", "c", "d"].map((x) => named(x)) }
              : {
                  ...base(name),
                  initialNumToRender: 9,
                  stickySectionHeadersEnabled: true,
                  renderSectionHeader: ({ section }: any) => named(section.title)
                };
          const page = await mount((turn) =>
            create(R[name], {
              ...props,
              ...more,
              stickyHeaderIndices: [0, 2],
              StickyHeaderComponent: Header,
              extraData: turn
            })
          );
          page.ids();
          await wait(30);
          const place = (header: string, y: number) =>
            headers[header].onLayout({
              nativeEvent: { layout: { x: 0, y, width: 90, height: 20 } }
            });
          place("head-1", 40);
          place("head-0", 0);
          page.turn();
          await wait(50);
          const ids = page.ids();
          seen.push([
            ids.filter((id) => !/^(list|own)/.test(id)),
            told,
            Object.values(headers).map((one) => [
              one.nextHeaderLayoutY,
              one.inverted,
              one.hiddenOnScroll,
              one.scrollViewHeight,
              typeof one.scrollAnimatedValue.interpolate
            ])
          ]);
          page.close();
        }
        return seen;
      }
    })),
    ...lists.map((name) => ({
      id: `${name} own scroll view`,
      covers: ["ScrollViewProps.children"],
      run: () =>
        drawn(name, {
          initialNumToRender: 3,
          renderScrollComponent: (props: any) =>
            create(R.View, { nativeID: "own", style: props.style })
        })
    })),
    ...lists.map((name) => ({
      id: `${name} keyboard notifications`,
      covers: [
        "ScrollViewProps.onKeyboardDidShow",
        "ScrollViewProps.onKeyboardDidHide"
      ],
      run: async () => {
        const log: any[] = [];
        const page = await mount(() =>
          create(R[name], {
            ...base(name),
            onKeyboardDidShow: (event: any) => log.push(event.endCoordinates.height),
            onKeyboardDidHide: () => log.push("hidden")
          })
        );
        page.ids();
        await wait(20);
        const endCoordinates = { screenX: 0, screenY: 500, width: 360, height: 220 };
        R.DeviceEventEmitter.emit("keyboardDidShow", { endCoordinates });
        R.DeviceEventEmitter.emit("keyboardDidHide", { endCoordinates });
        page.close();
        return log;
      }
    }))
  ];
}
