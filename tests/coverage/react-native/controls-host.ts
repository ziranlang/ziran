import type { Controls, Facts } from "./controls.ts";
import type { listHost, Node } from "./lists-host.ts";

/** One declaration of a style, the last one of its name. */
const style = (node: Node | undefined, name: string) =>
  [...String(node?.props.style ?? "").matchAll(/([^:;]+):([^;]*)/g)]
    .filter((match) => match[1].trim() === name)
    .at(-1)?.[2];

/** The font size, which can depend on the wish of the reader. */
const scaled = (node: Node) => {
  const size = String(style(node, "font-size")),
    [, base] = /([\d.]+)px/.exec(size) ?? [];
  if (!size.startsWith("calc")) {
    return Number(base);
  }
  const wish = style(node, "--rn-font") ?? style(node, "--rn-system");
  return Number(base) * Number(wish);
};

/** The facts of controls.ts from the elements of a page. */
export function controlHost(R: any, mount: ReturnType<typeof listHost>): Controls {
  const color = (value: any) => {
    const number = value == null ? undefined : R.processColor(value);
    return number == null ? undefined : number >>> 0;
  };
  const readers: Record<string, (nodes: Node[], texts: string) => Facts> = {
    TextInput: (nodes) => {
      const node = nodes.find(({ tag }) => tag === "input" || tag === "textarea")!,
        { props } = node;
      const caret = style(node, "caret-color");
      // The text for the key comes last and can have any character.
      const [, options, , label] = /^(.*?)(label=(.*))?$/.exec(
        props.editorOptions ?? ""
      )!;
      const option = (name: string) =>
        new RegExp(`${name}=([^;]*);`).exec(options)?.[1];
      return {
        submits: props.onKeyDown({ key: "Enter" }) === true,
        text: props.value ?? props.defaultValue ?? "",
        placeholder: props.placeholder ?? "",
        placeholderColor: color(style(node, "--rn-placeholder-color")),
        editable: !props.disabled,
        longest: props.maxLength,
        multiline: node.tag === "textarea",
        lines: props.rows,
        capitals: props.autoCapitalize,
        correct: props.autoCorrect,
        complete: props.autoComplete,
        focus: !!props.autoFocus,
        caretHidden: caret === "transparent",
        caret: color(caret),
        key: props.enterKeyHint,
        keyboard: props.inputMode ?? "text",
        secret: props.type === "password",
        selects: / 1$/.test(props.textSelection ?? ""),
        chosen: /^\d+ (\d+) (\d+)/
          .exec(props.textSelection ?? "")
          ?.slice(1)
          .map(Number),
        scaled: scaled(node),
        menu: option("menu") !== "off",
        whole: option("fullscreen") !== "off",
        fills: option("autofill") ?? "auto",
        drops: option("drops")?.split(",").filter(Boolean),
        label,
        handle: option("handle") && Number(option("handle")) >>> 0,
        align: style(node, "text-align"),
        place: style(node, "align-content")
      };
    },
    Switch: (nodes) => {
      const node = nodes.find(({ props }) => props.role === "switch")!;
      const part = (name: string) =>
        nodes.find(({ props }) => String(props.className).includes(name));
      return {
        on: node.props["aria-checked"],
        editable: !node.props.disabled,
        track: color(style(part("rn-switch-track"), "background-color")),
        thumb: color(style(part("rn-switch-thumb"), "background-color"))
      };
    },
    Button: (nodes, texts) => {
      const node = nodes.find(({ props }) => props.role === "button")!,
        { props } = node,
        text = nodes.find(({ props }) => String(props.className).includes("rn-text"))!;
      const state = Object.fromEntries(
        ["busy", "checked", "disabled", "expanded", "selected"]
          .map((name) => [name, props[`aria-${name}`]])
          .filter(([, value]) => value !== undefined)
      );
      return {
        title: texts,
        ground: color(style(node, "background-color")),
        color: color(style(text, "color")),
        state,
        label: props["aria-label"],
        grouped: props.accessible === true,
        hint: props["aria-description"] ?? props.accessibilityHint,
        actions: props.accessibilityActions?.items,
        hidden: !!props["aria-hidden"],
        // A name for tests is the ID of an element that has no other.
        test: props.id
      };
    },
    ActivityIndicator: (nodes) => spinner(nodes),
    ProgressBarAndroid: (nodes) => spinner(nodes),
    RefreshControl: (nodes) => {
      const svg = nodes.find(({ tag }) => tag === "svg");
      const scroll = nodes.find(({ props }) => props.onScrollPhase);
      const disc = nodes.find(
        (node) => style(node, "background-color") && node !== scroll
      );
      return {
        pulls: !!scroll?.props.scrollRules.scrollPulls,
        color: color(style(svg, "color")),
        ground: color(style(disc, "background-color")),
        size: svg?.props.width
      };
    },
    Modal: (nodes) => {
      const node = nodes.find(({ tag }) => tag === "dialog")!;
      return {
        opacity: Number(style(node.children[0], "opacity") ?? 1),
        test: node.props.id
      };
    },
    ScrollView: (nodes) => {
      const at = nodes.findIndex(({ props }) =>
          /rn-scroll/.test(props.className ?? "")
        ),
        node = nodes[at],
        rules = node.props.scrollRules,
        across = style(node, "overflow-x") === "auto";
      return {
        across,
        moves: !rules.scrollLocked,
        pages: !!rules.scrollPaging,
        interval: rules.snapInterval,
        offsets: rules.snapOffsets,
        align: rules.snapAlign,
        start: rules.snapStart !== false,
        end: rules.snapEnd !== false,
        one: !!rules.snapOne,
        rate: 1 - (rules.glideFriction ?? 0.015),
        over: rules.overScroll,
        nested: !rules.scrollYields,
        offset: rules.contentOffset,
        hold: rules.holdVisible && [rules.holdVisible.first, rules.holdVisible.top],
        throttle: rules.eventThrottle,
        fill: color(style(node.children[1], "background-color")),
        bar: style(node, "scrollbar-width") !== "none",
        opacity: Number(style(nodes[at + 1], "opacity") ?? 1),
        sticky: nodes[at + 1].children.flatMap((row, i) =>
          row.props.stickyPushed === undefined ? [] : [i]
        ),
        barStays: !!rules.barStays,
        fades: [rules.fadeStart ?? 0, rules.fadeEnd ?? 0],
        follows: !rules.focusRests
      };
    },
    Image: (nodes) => picture(nodes),
    ImageBackground: (nodes) => picture(nodes),
    Text: (nodes, texts) => {
      const node = nodes.find(({ props }) =>
        String(props.className).includes("rn-text")
      )!;
      return {
        text: texts,
        lines:
          style(node, "white-space") === "nowrap"
            ? 1
            : parseInt(style(node, "line-clamp") ?? "0"),
        selectable: style(node, "user-select") === "contain",
        ends:
          style(node, "text-overflow") === "clip" ||
          /no-ellipsis/.test(style(node, "line-clamp") ?? "")
            ? "clip"
            : "tail",
        fits: node.props.textFit !== undefined && [node.props.textFit],
        marks: color(node.props.selectionColor),
        scaled: scaled(node)
      };
    }
  };
  const spinner = (nodes: Node[]): Facts => {
    const node = nodes.find(({ props }) => props.role === "progressbar")!;
    const svg = nodes.find(({ tag }) => tag === "svg");
    const bar = nodes[nodes.indexOf(node) + 1];
    const line = !svg && !!bar;
    return {
      shown: !!bar,
      turns: node.props["aria-valuenow"] === undefined,
      line,
      size: parseFloat(style(node, "width") ?? "0"),
      color: color(line ? style(bar, "background-color") : style(svg, "color"))
    };
  };
  const picture = (nodes: Node[]): Facts => {
    const node = nodes.find(({ props }) => /rn-picture/.test(props.className ?? ""))!;
    return { tint: color(style(node, "color")), blur: node.props.imageBlur ?? 0 };
  };
  return async (draw, name) => {
    const page = await mount(draw);
    return {
      facts: () => readers[name](page.nodes(), page.words()),
      close: page.close
    };
  };
}
