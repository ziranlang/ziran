import { interactionID, interactionTag, interactionTree } from "./interaction.ts";
import { resolve } from "./event-host.ts";

export function interactionHost(R: any, create: any, render: any) {
  return (name: string, variant: number) => {
    const id = interactionID(name, variant),
      rootTag = interactionTag(name, variant);
    const registry = R.AppRegistry;
    registry.registerComponent(
      id,
      () => () => interactionTree(R, create, name, variant)
    );
    registry.runApplication(id, { rootTag });
    try {
      const expected =
        variant === 8 ? `chosen-${name}` : variant === 9 ? `original-${name}` : id;
      const props = resolve(render(rootTag), expected);
      if (!props) {
        throw Error(`Missing ${expected} on ${name}`);
      }
      const classes = (props.className ?? "").split(" ");
      return {
        id: props.id,
        testID: props.id,
        importantForAccessibility: props["aria-hidden"] === true,
        screenReaderFocusable: props.accessible === true,
        accessible: props.accessible === true,
        "aria-hidden": props["aria-hidden"] === true,
        hitSlop: props.pressSlop,
        focusable: props.tabIndex === 0,
        tabIndex: props.tabIndex,
        pointerEvents: classes.includes("rn-box-only")
          ? "box-only"
          : classes.includes("rn-box-none")
            ? "box-none"
            : undefined
      };
    } finally {
      registry.unmountApplicationComponentAtRootTag(rootTag);
    }
  };
}
