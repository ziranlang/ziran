import { jsx } from "../../modules/react/jsx-runtime.c";
import { renderToStaticMarkup } from "../../modules/react/server.c";

// The compiler's memo cache is a hook, so read it while a component renders.
export function renderCached(cache: (size: number) => any[], text: string): string {
  function View() {
    const slots = cache(2);
    slots[0] = text;
    return jsx("i", { children: slots[0] });
  }
  return renderToStaticMarkup(jsx(View, {}));
}

export async function hasPrelude(
  result: Promise<{ prelude: object }>
): Promise<boolean> {
  return typeof (await result).prelude === "object";
}
