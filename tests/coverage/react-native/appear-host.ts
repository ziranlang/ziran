import { wait } from "./case.ts";
import type { Appear } from "./appear.ts";
import type { listHost } from "./lists-host.ts";

export function appearHost(mount: ReturnType<typeof listHost>): Appear {
  return async (draw) => {
    let done = false;
    const page = await mount(() =>
      draw(() => {
        done = true;
      })
    );
    try {
      for (let i = 0; i < 400 && !done; i++) {
        page.ids();
        await wait(20);
      }
      const { props } = page.nodes().find((node) => node.tag === "img")!;
      const moves = /rn-appear (\d+)ms/.exec(props.style ?? "");
      return moves ? Number(moves[1]) : props.fadeDuration;
    } finally {
      page.close();
    }
  };
}
