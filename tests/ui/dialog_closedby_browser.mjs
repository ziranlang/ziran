import assert from "node:assert/strict";
import path from "node:path";
import { chromium } from "playwright-core";

// What closes a dialog with each closedby: the same in the browser's own dialogs
// and in ours. Build first:
//   ./ziran build tests/ui/dialog_closedby.tsx --target web -o build/dialog-closedby-web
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

const inside = [200, 335],
  beside = [350, 560];
const actions = {
  "a click beside it": [beside, beside],
  "from inside to beside": [inside, beside],
  "from beside to inside": [beside, inside],
  "a click inside": [inside, inside],
  Escape: undefined
};

async function told(name) {
  const page = await browser.newPage({ viewport: { width: 400, height: 600 } });
  const lines = [],
    result = {};
  page.on("pageerror", (error) => lines.push(`error ${error.message}`));
  page.on("console", (message) => lines.push(message.text().trim()));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.basename(new URL(route.request().url()).pathname);
    const directory = file === "dialog_closedby.html" ? import.meta.dirname : built;
    return route.fulfill({ path: path.join(directory, file) });
  });
  for (let index = 0; index < 5; index++) {
    for (const [action, points] of Object.entries(actions)) {
      await page.goto(`http://127.0.0.1/${name}`);
      const show = page.getByRole("button", { name: "Show " + index });
      await show.waitFor();
      await page.waitForTimeout(name === "dialog_closedby.html" ? 100 : 1200);
      const box = await show.boundingBox();
      await page.mouse.click(box.x + 5, box.y + 5);
      await page.waitForTimeout(300);
      lines.length = 0;
      if (points) {
        await page.mouse.move(...points[0]);
        await page.mouse.down();
        await page.mouse.move(...points[1], { steps: 4 });
        await page.mouse.up();
      } else {
        await page.keyboard.press("Escape");
      }
      await page.waitForTimeout(400);
      result[`${index} ${action}`] = lines.join(", ");
    }
  }
  await page.close();
  return result;
}

try {
  const own = await told("dialog_closedby.html"),
    ours = await told("dialog-closedby-web.html");
  assert.equal(own["0 a click beside it"], "cancel, closed");
  assert.equal(own["1 a click beside it"], "");
  assert.equal(own["1 Escape"], "cancel, closed");
  assert.equal(own["2 Escape"], "");
  assert.deepEqual(ours, own);
  console.log("Dialogs in a browser: closedby closes ours as it closes the browser's");
} finally {
  await browser.close();
}
