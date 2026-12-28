import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function displayGlobals(p: Probes) {
  const { run } = browserProbes(p);
  const frame = `const frame=document.createElement("iframe");frame.width="220";document.body.appendChild(frame);const child=frame.contentWindow!;`;
  run(
    "screen",
    frame +
      `const s=globalThis.screen;print(s===window.screen,s===child.screen,s.width>0,s.height>0);`
  );
  run(
    "visualViewport",
    frame +
      `const v=globalThis.visualViewport!,nested=child.visualViewport!;print(v===window.visualViewport,v===nested,v.scale,v.width>0,v.height>0);
    print(nested.width);frame.width="180";print(nested.width,child.visualViewport===nested);
    const box=document.createElement("div");box.style.height="4000px";document.body.appendChild(box);window.scrollTo(0,25);print(v.pageTop,window.visualViewport===v);`
  );
}
