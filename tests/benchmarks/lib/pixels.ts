import type { Browser } from "playwright-core";

export interface PixelComparison {
  pixels: number;
  /** Mean largest per-channel difference over all compared pixels. */
  meanDiff: number;
  maxDiff: number;
  /** Fraction of pixels whose largest per-channel difference is within tolerance. */
  within: number;
}

// Decodes both PNG screenshots in one throwaway Chromium page, so the runner
// needs no image library, and compares the canvases pixel by pixel.
export async function comparePixels(
  browser: Browser,
  first: Buffer,
  second: Buffer,
  tolerance: number
): Promise<PixelComparison> {
  const page = await browser.newPage();
  try {
    const decode = (shot: Buffer) =>
      page.evaluate(async (base64: string) => {
        const image = new Image();
        image.src = `data:image/png;base64,${base64}`;
        await image.decode();
        const canvas = document.createElement("canvas");
        canvas.width = image.width;
        canvas.height = image.height;
        const context = canvas.getContext("2d", { willReadFrequently: true });
        if (!context) {
          throw Error("missing 2d context");
        }
        context.drawImage(image, 0, 0);
        return Array.from(context.getImageData(0, 0, canvas.width, canvas.height).data);
      }, shot.toString("base64"));
    const a = (await decode(first)) as number[];
    const b = (await decode(second)) as number[];
    if (a.length !== b.length) {
      throw Error(`Canvas pixel counts differ: ${a.length / 4} vs ${b.length / 4}`);
    }
    return await page.evaluate(
      ([a, b, tolerance]) => {
        const pixels = a.length / 4;
        let sum = 0;
        let max = 0;
        let within = 0;
        for (let i = 0; i < pixels; i++) {
          const offset = i * 4;
          const diff = Math.max(
            Math.abs(a[offset] - b[offset]),
            Math.abs(a[offset + 1] - b[offset + 1]),
            Math.abs(a[offset + 2] - b[offset + 2])
          );
          sum += diff;
          if (diff > max) {
            max = diff;
          }
          if (diff <= tolerance) {
            within++;
          }
        }
        return {
          pixels,
          meanDiff: sum / pixels,
          maxDiff: max,
          within: within / pixels
        };
      },
      [a, b, tolerance] as [number[], number[], number]
    );
  } finally {
    await page.close();
  }
}
