import type { ReadLook } from "./looks.ts";
import type { listHost } from "./lists-host.ts";

/** The parts of a list in CSS, not those inside its functions. */
const parts = (text: string, mark: RegExp) => {
  const found: string[] = [""];
  let depth = 0;
  for (const ch of text) {
    depth += ch === "(" ? 1 : ch === ")" ? -1 : 0;
    if (!depth && mark.test(ch)) {
      found.push("");
    } else {
      found[found.length - 1] += ch;
    }
  }
  return found.map((part) => part.trim()).filter(Boolean);
};
const length = (text: string) => (/^-?[\d.]+px$/.test(text) ? parseFloat(text) : text);

/** Reads looks.ts from the CSS of an element. */
export function lookHost(R: any, mount: ReturnType<typeof listHost>): ReadLook {
  const color = (text: string) => R.processColor(text) >>> 0;
  const shadow = (text: string) => {
    const words = parts(text, / /),
      sizes = words.filter((word) => typeof length(word) === "number").map(length),
      ink = words.find((word) => /^(#|rgb|black)/.test(word));
    return {
      x: sizes[0],
      y: sizes[1],
      blur: sizes[2] ?? 0,
      spread: sizes[3] ?? 0,
      color: color(ink ?? "black"),
      inset: words.includes("inset")
    };
  };
  const image = (text: string) => {
    const [head, ...stops] = parts(
      text.slice(text.indexOf("(") + 1, text.lastIndexOf(")")),
      /,/
    );
    return {
      type: text.slice(0, text.indexOf("(")),
      angle: head === "to right" ? 90 : parseFloat(head),
      stops: stops.map((stop) => {
        const [ink, place] = parts(stop, / /);
        return [color(ink), place];
      })
    };
  };
  const pair = (text: string) => parts(text, / /).map(length);
  return async (element, look) => {
    const page = await mount(() => element);
    const nodes = page.nodes(),
      own = nodes.find((node) => node.props.id === "own")!,
      { props } = own;
    page.close();
    const style = (name: string): string | undefined =>
      [...String(props.style ?? "").matchAll(/([^:;]+):([^;]*)/g)]
        .filter((match) => match[1].trim() === name)
        .at(-1)?.[2];
    const list = (name: string) => parts(style(name) ?? "", /,/);
    if (look === "shadow") {
      return list("box-shadow").map(shadow);
    } else if (look === "raised") {
      const [below] = list("box-shadow").map(shadow);
      return below ? [Number(below.y) * 2, below.color % 0x1000000] : null;
    } else if (look === "image") {
      return list("background-image").map(image);
    } else if (look === "size" || look === "repeat") {
      return list(`background-${look}`).map(pair);
    } else if (look === "position") {
      return list("background-position").map((text) => {
        const words = pair(text);
        return [words[words.indexOf("left") + 1], words[words.indexOf("top") + 1]];
      });
    } else if (look === "origin") {
      return pair(style("transform-origin")!).slice(0, 2);
    } else if (look === "textShadow") {
      const { x, y, blur, color: ink } = shadow(style("text-shadow")!);
      return [x, y, blur, ink];
    } else if (look === "place") {
      return style("align-content") ?? "start";
    } else if (look === "cursor") {
      return style("cursor");
    } else if (look === "way") {
      return style("direction") ?? "auto";
    } else if (look === "line") {
      return color(style("text-decoration-color")!);
    } else if (look === "dashes") {
      return style("text-decoration-style");
    } else if (look === "ground") {
      return color(style("background-color")!);
    } else if (look === "under") {
      // The strip starts and ends with a clear part.
      const ink = /(rgba?\([^)]*\)) 8px/.exec(style("background-image") ?? "")?.[1];
      return ink ? color(ink) : null;
    } else if (look === "filter") {
      const text = style("filter")!;
      return (text === "none" ? [] : parts(text, / /)).map((effect) => {
        const name = effect.slice(0, effect.indexOf("(")),
          value = effect.slice(name.length + 1, -1);
        if (name === "drop-shadow") {
          const { x, y, blur, color: ink } = shadow(value);
          return ["dropShadow", x, y, blur, ink];
        }
        return [name === "hue-rotate" ? "hueRotate" : name, parseFloat(value)];
      });
    } else if (look === "even") {
      return style("text-wrap-style") === "balance";
    } else if (look === "links") {
      return nodes
        .filter((node) => node !== own && typeof node.props.onClick === "function")
        .map((node) => node.text());
    } else if (look === "blend") {
      return style("mix-blend-mode") ?? "normal";
    } else if (look === "isolated") {
      return style("isolation") === "isolate";
    } else if (look === "back") {
      return Number(style("opacity") ?? 1);
    } else if (look === "selects") {
      return style("user-select") === "contain";
    }
    return color(style("color")!);
  };
}
