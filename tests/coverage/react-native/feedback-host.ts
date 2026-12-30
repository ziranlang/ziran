import type { HoldHost } from "./feedback.ts";
import type { listHost, Node } from "./lists-host.ts";

/** Presses a control with the events that the renderer of ZX sends to its element. */
export function holdHost(R: any, mount: ReturnType<typeof listHost>): HoldHost {
  return async (element) => {
    const page = await mount(() => element),
      manager = R.NativeModules.SoundManager,
      play = manager.playTouchSound;
    let count = 0;
    manager.playTouchSound = () => {
      count++;
    };
    const find = (id: string) =>
      page.nodes().find((node: Node) => node.props.id === id)!.props;
    const css = (props: any) => {
      // The window asks a moving view before it draws.
      props.onFrame?.(performance.now());
      return String(
        (typeof props.style === "function" ? props.style() : props.style) ?? ""
      );
    };
    const style = (props: any, name: string) =>
      [...css(props).matchAll(/([^:;]+):([^;]*)/g)]
        .filter((match) => match[1].trim() === name)
        .at(-1)?.[2];
    // A control can fade its child or a box around it.
    const opacity = (node: Node): number =>
      node.children.reduce(
        (found, child) =>
          found || child.props.id === "inner" || opacity(child)
            ? found ||
              Number(style(child.props, "opacity") ?? 1) *
                (child.props.id === "inner" ? 1 : opacity(child))
            : 0,
        0
      );
    const send = (phase: string) => {
      const event = {
        pointerType: "touch",
        clientX: 6,
        clientY: 9,
        offsetX: 2,
        offsetY: 3
      };
      for (const capture of [true, false]) {
        find("own").onResponder?.({
          ...event,
          target: { id: "own" },
          currentTarget: { id: "own" },
          capture,
          rank: 0,
          phase
        });
      }
      const own = find("own"),
        told = { ...event, target: { id: "own" } };
      if (phase === "start") {
        own.onPointerDown?.(told);
      } else if (phase === "end") {
        own.onPointerUp?.(told);
        if (!own.onPointerDown) {
          // A control that doesn't follow the pointer gets the click.
          own.onClick?.({ ...told, currentTarget: { id: "own" }, detail: 1 });
        }
      }
    };
    const point = (identifier: number) => ({
      identifier,
      pageX: 6 + 9 * identifier,
      pageY: 9,
      locationX: 2 + 9 * identifier,
      locationY: 3
    });
    return {
      finger: (phase, id, down) => {
        for (const capture of [true, false]) {
          find("own").onResponder?.({
            pointerType: "touch",
            target: { id: "own" },
            currentTarget: { id: "own" },
            touches: down.map(point),
            changedTouches: [point(id)],
            capture,
            rank: 0,
            phase
          });
        }
      },
      press: () => send("start"),
      blocks: () => find("own").pointerYields === false,
      release: () => {
        send("end");
        send("over");
      },
      look: () => {
        const ground = style(find("own"), "background-color");
        return {
          ground: ground ? R.processColor(ground) >>> 0 : null,
          inner: opacity(page.nodes().find(({ props }) => props.id === "own")!),
          own: Number(Number(style(find("own"), "opacity") ?? 1).toFixed(2))
        };
      },
      ripple: () => {
        const parts = page.nodes().find(({ props }) => props.id === "own")!.children,
          at = parts.findIndex(
            (part) =>
              style(part.props, "position") === "absolute" &&
              style(part.props, "pointer-events") === "none"
          );
        if (at < 0) {
          return null;
        }
        const { props } = parts[at].children[0].children[0],
          color = R.processColor(style(props, "background-color")) >>> 0,
          radius = parseFloat(style(props, "border-radius") ?? "0");
        return {
          over: at > 0,
          color: color === 0x1f000000 ? "theme" : color,
          cut: style(parts[at].props, "overflow") === "hidden",
          radius: radius || null,
          // The circle of a view without a size stays in its middle.
          from: radius
            ? ["x", "y"].map((name) => parseFloat(style(props, `--rn-${name}`)!))
            : null
        };
      },
      sounds: () => count,
      close: () => {
        manager.playTouchSound = play;
        page.close();
      }
    };
  };
}
