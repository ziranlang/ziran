import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

// Our picture of the SVG in svg_transform.tsx beside the browser's. Build first:
//   ./ziran build tests/ui/svg_transform.tsx --target web -o build/svg-transform-web
const built = path.resolve(process.env.BUILD_DIR ?? "build");
const env = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  env,
  args: [
    "--no-sandbox",
    "--use-gl=angle",
    "--use-angle=swiftshader",
    "--enable-unsafe-swiftshader"
  ]
});
try {
  const page = await browser.newPage({ viewport: { width: 400, height: 400 } });
  const errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  await page.route("http://127.0.0.1/**", (route) =>
    route.fulfill({
      path: path.join(built, path.basename(new URL(route.request().url()).pathname))
    })
  );
  await page.goto("http://127.0.0.1/svg-transform-web.html");
  await page.locator("canvas").waitFor();
  await page.waitForTimeout(2000);
  const ours = (await page.screenshot()).toString("base64");
  const source = fs.readFileSync(
    path.join(import.meta.dirname, "svg_transform.tsx"),
    "utf8"
  );
  const markup = source
    .slice(source.indexOf("<svg"), source.indexOf("</svg>") + 6)
    .replace(/=\{([^}]*)\}/g, '="$1"');
  await page.setContent(
    `<style>body{margin:0;font:16px sans-serif}</style>${markup}`
  );
  const own = (await page.screenshot()).toString("base64");
  // For every painted pixel of one picture the other needs a similar one next to it.
  const missing = await page.evaluate(
    async ([a, b]) => {
      const pixels = async (data) => {
        const image = new Image();
        image.src = "data:image/png;base64," + data;
        await image.decode();
        const canvas = new OffscreenCanvas(400, 400).getContext("2d");
        canvas.drawImage(image, 0, 0);
        return canvas.getImageData(0, 0, 400, 400).data;
      };
      const [one, two] = [await pixels(a), await pixels(b)];
      const count = (from, to) => {
        const boxes = {};
        for (let y = 2; y < 398; y++) {
          for (let x = 2; x < 398; x++) {
            const at = (y * 400 + x) * 4;
            if (from[at] + from[at + 1] + from[at + 2] > 560) {
              continue;
            }
            let near = false;
            for (let dy = -2; dy <= 2 && !near; dy++) {
              for (let dx = -2; dx <= 2 && !near; dx++) {
                const other = at + (dy * 400 + dx) * 4;
                near = [0, 1, 2].every(
                  (c) => Math.abs(from[at + c] - to[other + c]) < 70
                );
              }
            }
            if (!near) {
              const box = `${Math.floor(x / 40) * 40},${Math.floor(y / 40) * 40}`;
              boxes[box] = (boxes[box] ?? 0) + 1;
            }
          }
        }
        return boxes;
      };
      return { ours: count(one, two), browser: count(two, one) };
    },
    [ours, own]
  );
  assert.deepEqual(errors, []);
  if (process.env.PICTURES) {
    fs.writeFileSync(`${process.env.PICTURES}-ours.png`, ours, "base64");
    fs.writeFileSync(`${process.env.PICTURES}-browser.png`, own, "base64");
  }
  for (const boxes of Object.values(missing)) {
    for (const [box, count] of Object.entries(boxes)) {
      assert.ok(count < 8, `${count} pixels differ in the square at ${box}`);
    }
  }
  console.log("SVG transforms and text baselines: as in the browser");
} finally {
  await browser.close();
}
