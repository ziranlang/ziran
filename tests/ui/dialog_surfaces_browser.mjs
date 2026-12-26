// ./ziran build tests/ui/dialog_surfaces.tsx --target web -o build/view
// node tests/ui/dialog_surfaces_browser.mjs build [evidence-directory]
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [, , directory, evidence] = process.argv;
assert(directory, "pass the compiled web fixture directory");
if (evidence) {
  fs.mkdirSync(evidence, { recursive: true });
}
const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
});

async function check(viewport) {
  const page = await browser.newPage({ viewport, deviceScaleFactor: 1 });
  const events = [],
    errors = [];
  page.on("pageerror", (error) => errors.push(error.message));
  page.on("console", (message) => {
    const text = message.text().trim();
    if (/^(show|cancel) /.test(text)) {
      events.push(text);
    }
  });
  await page.clock.setFixedTime(new Date("2026-01-01T00:00:00Z"));
  await page.route("http://dialog.test/**", (route) => {
    const file = path.basename(new URL(route.request().url()).pathname);
    return route.fulfill({ path: path.join(directory, file) });
  });
  await page.goto("http://dialog.test/view.html");
  const focused = () => page.evaluate(() => document.activeElement.id);
  const rawTrees = new Map();
  for (const id of ["raw", "composed"]) {
    const opener = page.locator(`#open-${id}`);
    const dialog = page.getByRole("dialog", { name: "Edit" });
    const close = dialog.getByRole("button", { name: "Close" });
    for (const action of ["Escape", "outside", "button"]) {
      events.length = 0;
      await opener.click();
      await dialog.waitFor();
      assert.equal(await dialog.getAttribute("id"), id);
      await close.waitFor();
      await dialog.getByRole("textbox", { name: "Name" }).waitFor();
      assert.equal(await focused(), `${id}-name`);
      const box = await dialog.boundingBox();
      assert(
        box.x > 0 &&
          box.y > 0 &&
          box.x + box.width <= viewport.width &&
          box.y + box.height <= viewport.height
      );
      const tree = await dialog.ariaSnapshot();
      if (id === "raw") {
        rawTrees.set(action, tree);
      } else {
        assert.equal(tree, rawTrees.get(action));
      }
      const record = {
        viewport,
        id,
        action,
        box,
        focus: await focused(),
        font: await dialog.evaluate((node) => getComputedStyle(node).font),
        scale: await page.evaluate(() => window.devicePixelRatio),
        tree: await page.locator("body").ariaSnapshot()
      };
      const name = `${viewport.width}-${id}-${action}`;
      if (evidence) {
        await page.screenshot({
          path: path.join(evidence, name + ".png"),
          animations: "disabled",
          caret: "hide"
        });
      }
      if (action === "Escape") {
        await page.keyboard.press("Escape");
      } else if (action === "outside") {
        await page.mouse.click(2, viewport.height - 2);
      } else {
        await close.click();
      }
      await dialog.waitFor({ state: "hidden" });
      record.events = [...events];
      record.returnFocus = await focused();
      if (evidence) {
        fs.writeFileSync(
          path.join(evidence, name + ".json"),
          JSON.stringify(record, null, 2) + "\n"
        );
      }
      assert.deepEqual(events, [`show ${id}`, `cancel ${id}`]);
      assert.equal(record.returnFocus, `open-${id}`);
    }
  }
  assert.deepEqual(errors, []);
  await page.close();
}

try {
  await check({ width: 390, height: 844 });
  await check({ width: 1280, height: 900 });
  console.log("PASS raw and composed dialog focus, names and dismissal at both widths");
} finally {
  await browser.close();
}
