import type { Tap } from "./taps.ts";
import type { listHost } from "./lists-host.ts";

/* The window reads the rule of the scroll view before anything in it gets the tap:
 * "never" only takes the focus away, "handled" does so where nothing answers, and
 * "always" leaves it. */
export function tapHost(R: any, create: any, mount: ReturnType<typeof listHost>): Tap {
  return async (props, on) => {
    const field: any = { current: null };
    const page = await mount(() =>
      create(R.ScrollView, props, create(R.TextInput, { ref: field }))
    );
    const { State } = R.TextInput;
    page.nodes();
    State.focusTextInput(field.current);
    const scroll = page
      .nodes()
      .find(
        (node) => node.props.scrollRules && /rn-scroll/.test(node.props.className ?? "")
      )!;
    if (on === "drag") {
      const currentTarget = { scrollLeft: 0, scrollTop: 4 };
      scroll.props.onScrollPhase?.({ phase: "drag", currentTarget });
    }
    const rule = scroll.props.scrollRules.persistTaps;
    const pressed = on === "button" && rule !== "never";
    if ((rule === "never" && on !== "drag") || (rule === "handled" && on === "view")) {
      State.blurTextInput(field.current);
    }
    const focused = State.currentlyFocusedInput() === field.current;
    State.blurTextInput(field.current);
    page.close();
    return { pressed, focused };
  };
}
