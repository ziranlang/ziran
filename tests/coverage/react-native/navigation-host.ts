import { navigationTree, navigationID, navigators, directions } from "./navigation.ts";
import { resolve } from "./event-host.ts";

export function navigationHost(R: any, create: any, render: any) {
  const refs: any[] = [];
  const rootTag = 5001;
  const registry = R.AppRegistry;
  const Main = ({ ready }: any) => navigationTree(R, create, refs, ready);
  let tree: any;
  return (name: string, direction: string) => {
    if (!tree) {
      registry.registerComponent("Navigation", () => Main);
      for (const ready of [false, true]) {
        registry.runApplication("Navigation", { rootTag, initialProps: { ready } });
        // Evaluate the deferred root once per update, before reading any refs.
        tree = render(rootTag).children[0]();
      }
    }
    const props = resolve(tree, navigationID(name));
    if (!props) {
      throw Error(`Missing mounted ${name}`);
    }
    const key = direction === "Forward" ? "Tab" : "Arrow" + direction;
    if (key === "Tab") {
      props.onKeyDown({ key, shiftKey: true });
      if (refs.some((ref: any) => ref.isFocused())) {
        throw Error(`Shift+Tab followed the forward target on ${name}`);
      }
    }
    const handled = props.onKeyDown({ key, shiftKey: false });
    const index = refs.findIndex((ref: any) => ref.isFocused());
    if (index >= 0) {
      refs[index].blur();
    }
    if (name === navigators.at(-1) && direction === directions.at(-1)) {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
    return handled ? index : -1;
  };
}
