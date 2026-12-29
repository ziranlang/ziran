import { readerID, readerTree, readers } from "./accessibility.ts";
import { resolve } from "./event-host.ts";

export function readerHost(R: any, create: any, render: any) {
  return (name: string, alias: boolean) => {
    const id = readerID(name, alias);
    const rootTag = 4001 + readers.indexOf(name) * 20 + (alias ? 10 : 0);
    const registry = R.AppRegistry;
    registry.registerComponent(id, () => () => readerTree(R, create, name, alias));
    registry.runApplication(id, { rootTag });
    try {
      const props = resolve(render(rootTag), id);
      if (!props) {
        throw Error(`Missing accessibility host ${id}`);
      }
      if (!alias && props.accessibilityActions?.perform) {
        for (const action of props.accessibilityActions.items) {
          props.accessibilityActions.perform(action.name);
        }
      }
      return {
        ...props,
        accessibilityLabel: props["aria-label"],
        accessibilityLabelledBy: props["aria-labelledby"],
        accessibilityHint: props["aria-description"],
        accessibilityRole: props.role,
        accessibilityActions: props.accessibilityActions?.items,
        accessibilityLiveRegion: props["aria-live"],
        accessibilityState: {
          busy: props["aria-busy"],
          checked: props["aria-checked"],
          disabled: props["aria-disabled"],
          expanded: props["aria-expanded"],
          selected: props["aria-selected"]
        },
        accessibilityValue: {
          min: props["aria-valuemin"],
          max: props["aria-valuemax"],
          now: props["aria-valuenow"],
          text: props["aria-valuetext"]
        }
      };
    } finally {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
