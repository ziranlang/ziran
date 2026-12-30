import type { Case } from "./case.ts";
import type { Shape } from "./replaced.ts";

/* Properties that tell the Android host how to draw faster and that a program cannot see:
 * the page is the same with and without them, and a name for tests changes it, which shows
 * that the comparison sees a difference. React Native hands them to the host, so its own
 * page has them besides. */
const hints: Record<string, any> = {
  collapsable: false,
  collapsableChildren: false,
  needsOffscreenAlphaCompositing: true,
  removeClippedSubviews: true,
  renderToHardwareTextureAndroid: true
};
const pictures: Record<string, any> = {
  ...hints,
  internal_analyticTag: "tag",
  resizeMethod: "resize",
  resizeMultiplier: 2,
  progressiveRenderingEnabled: true
};
const own: Record<string, Record<string, any>> = {
  Image: pictures,
  ImageBackground: pictures,
  ScrollView: { ...hints, scrollPerfTag: "tag" },
  Modal: { hardwareAccelerated: true },
  FlatList: { removeClippedSubviews: true },
  SectionList: { removeClippedSubviews: true }
};
const controls = [
  "View",
  "Pressable",
  "Image",
  "ImageBackground",
  "TextInput",
  "ScrollView",
  "FlatList",
  "SectionList",
  "Switch",
  "ActivityIndicator",
  "ProgressBarAndroid",
  "RefreshControl",
  "KeyboardAvoidingView",
  "DrawerLayoutAndroid",
  "Modal"
];
/* These hand `hasTVPreferredFocus` to their view, which then takes the focus.
 * tests/ui/react_text_measures.py shows that in a window. */
const focused = [
  "ImageBackground",
  "TextInput",
  "Switch",
  "ActivityIndicator",
  "ProgressBarAndroid",
  "DrawerLayoutAndroid",
  "RefreshControl",
  "KeyboardAvoidingView",
  "View",
  "Pressable",
  "Image",
  "ScrollView",
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableNativeFeedback",
  "Button"
];
const parents = [
  "View",
  "Pressable",
  "KeyboardAvoidingView",
  "DrawerLayoutAndroid",
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableWithoutFeedback",
  "TouchableNativeFeedback",
  "RefreshControl"
];
const named = [
  "Image",
  "DrawerLayoutAndroid",
  "RefreshControl",
  "Switch",
  "ActivityIndicator",
  "ProgressBarAndroid",
  "ScrollView",
  "TouchableWithoutFeedback"
];
const holds = (text: string, part: string) => text.includes(part);

export function plainCases(R: any, create: any, shape: Shape): Case[] {
  const made = (name: string, props: any, id = "child") => {
    const child = create(R.View, {}, create(R.View, { nativeID: id }));
    const row = () => child;
    const more: Record<string, any> = {
      Image: { source: { uri: "a.png" } },
      ImageBackground: { source: { uri: "a.png" } },
      FlatList: { data: [1, 2], renderItem: row },
      SectionList: { sections: [{ data: [1, 2] }], renderItem: row },
      DrawerLayoutAndroid: { renderNavigationView: () => create(R.View, {}) },
      Button: { title: "go" }
    };
    const all = { ...more[name], ...props };
    if (name === "RefreshControl") {
      return create(R.ScrollView, {
        refreshControl: create(R.RefreshControl, { refreshing: false, ...all }, child)
      });
    }
    return parents.includes(name) || name === "ScrollView"
      ? create(R[name], all, child)
      : create(R[name], all);
  };
  const seen = async (name: string, props: any, id?: string) => {
    const { text, close } = await shape(made(name, props, id));
    close();
    return text;
  };
  return [
    ...controls.flatMap((name) =>
      Object.entries(own[name] ?? hints).map(([property, value]) => ({
        id: `${name} page with ${property}`,
        covers: [
          `${name}Props.${property}`,
          ...(name === "Modal" ? [`ModalPropsAndroid.${property}`] : [])
        ],
        run: async () => {
          // Leave out the property itself, and a wrapper's own setting of it.
          const bare = (text: string) =>
            text
              .replace(new RegExp(`"${property}=[^,\\]]*,?`, "g"), "")
              .replaceAll(",]", "]");
          const plain = bare(await seen(name, {}));
          return [
            bare(await seen(name, { [property]: value })) === plain,
            bare(await seen(name, { testID: "other" })) === plain
          ];
        }
      }))
    ),
    ...focused.map((name) => ({
      id: `${name} asks for the focus`,
      covers: [`${name}Props.hasTVPreferredFocus`],
      run: async () => {
        const asks = (text: string) =>
          /"(hasTVPreferredFocus|autoFocus)=true"/.test(text);
        return [
          asks(await seen(name, {})),
          asks(await seen(name, { hasTVPreferredFocus: true })),
          asks(await seen(name, { hasTVPreferredFocus: false }))
        ];
      }
    })),
    ...parents.map((name) => ({
      id: `${name} draws its children`,
      covers: [`${name}Props.children`],
      run: async () => {
        const text = await seen(name, {}, "only-child");
        return holds(text, "only-child");
      }
    })),
    ...named.map((name) => ({
      id: `${name} takes an id`,
      covers: [`${name}Props.id`, `${name}Props.nativeID`],
      run: async () => [
        holds(await seen(name, { id: "own-name" }), "own-name"),
        holds(await seen(name, { nativeID: "own-name" }), "own-name"),
        holds(await seen(name, { nativeID: "other", id: "own-name" }), "own-name")
      ]
    }))
  ];
}
