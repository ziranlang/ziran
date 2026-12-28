import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Decode the page's own PNG. Keep the encoded bytes out of the comparison since
// the browser and the native host use different encoders.
export function images(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const img=document.createElement("img"),canvas=document.createElement("canvas");
    canvas.width=4;canvas.height=3;const c=canvas.getContext("2d")!;
    c.fillStyle="#008800";c.fillRect(0,0,4,3);const url=canvas.toDataURL();`;
  run(
    "HTMLImageElement.complete",
    setup +
      `print(img.complete);img.src=url;await img.decode();print(img.complete,img.naturalWidth);`,
    true
  );
  run(
    "HTMLImageElement.currentSrc",
    setup +
      `print(img.currentSrc==="");img.src=url;await img.decode();print(img.currentSrc===url);`,
    true
  );
  for (const [key, dimension] of [
    ["naturalWidth", "width"],
    ["naturalHeight", "height"]
  ]) {
    run(
      `HTMLImageElement.${key}`,
      setup +
        `img.${dimension}=20;print(img.${key});img.src=url;await img.decode();print(img.${key},img.${dimension});`,
      true
    );
  }
  run(
    "HTMLImageElement.decode",
    setup +
      `img.src=url;await img.decode();c.clearRect(0,0,4,3);c.drawImage(img,0,0);
    print(c.getImageData(2,1,1,1).data.join(","));`,
    true
  );
  run(
    "HTMLImageElement.loading",
    `const img=document.createElement("img");print(img.loading);img.loading="lazy";
    print(img.getAttribute("loading"),img.loading);img.setAttribute("loading","EAGER");print(img.loading);
    img.setAttribute("loading"," lazy");print(img.loading,img.getAttribute("loading"));`
  );
}
