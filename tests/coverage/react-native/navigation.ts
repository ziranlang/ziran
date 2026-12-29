import { controls } from "./events.ts";
import type { Case } from "./case.ts";

export const navigators = [
  ...controls,
  "Button",
  "TouchableOpacity",
  "TouchableHighlight",
  "TouchableNativeFeedback",
  "FlatList",
  "SectionList",
  "VirtualizedList"
];
export const directions = ["Down", "Right", "Forward", "Up", "Left"];
export const navigationID = (name: string) => `navigate-${name}`;

export function navigationTree(R: any, create: any, refs: any[], ready: boolean) {
  const inputs = directions.map((key, i) =>
    create(R.TextInput, {
      key,
      ref: (input: any) => {
        refs[i] = input;
      }
    })
  );
  const sources = ready
    ? navigators.map((name, i) => {
        const id = navigationID(name);
        const props: any = {
          key: name,
          focusable: true,
          ...(name === "Button"
            ? { testID: id, title: "Continue", onPress: () => {} }
            : { nativeID: id })
        };
        directions.forEach((direction, j) => {
          props["nextFocus" + direction] = R.findNodeHandle(
            refs[(i + 2 * j) % directions.length]
          );
        });
        if (name === "Image" || name === "ImageBackground") {
          props.source = { uri: "sample.png" };
        }
        if (name === "DrawerLayoutAndroid") {
          props.renderNavigationView = () => create(R.View, {});
        }
        if (name === "RefreshControl") {
          return create(R.ScrollView, {
            key: name,
            refreshControl: create(R.RefreshControl, { ...props, refreshing: false })
          });
        }
        if (name.endsWith("List")) {
          Object.assign(props, {
            data: [],
            sections: [],
            renderItem: () => null,
            ...(name === "VirtualizedList"
              ? { getItem: () => null, getItemCount: () => 0 }
              : {})
          });
        }
        if (name.startsWith("Touchable")) {
          return create(R[name], props, create(R.View, {}));
        }
        return create(R[name], props);
      })
    : [];
  return create(R.View, {}, ...inputs, ...sources);
}

export function navigation(read: (name: string, direction: string) => number): Case[] {
  return navigators.flatMap((name) =>
    directions.map((direction) => ({
      id: `${name}.nextFocus${direction} destination`,
      covers: [
        // A list hands them to its scroll view.
        `${name.endsWith("List") ? "ScrollView" : name}Props.nextFocus${direction}`
      ],
      run: () => {
        const index = read(name, direction);
        if (index < 0) {
          throw Error(`Unresolved ${name} ${direction}`);
        }
        return index;
      }
    }))
  );
}
