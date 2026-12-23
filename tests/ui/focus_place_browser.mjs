import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

// A field that appears above the focused one takes neither its focus nor its text, also
// while an input method composes. Build first:
//   ./ziran build tests/ui/focus_place.tsx --target web -o build/focus-place-web
//   ./ziran build modules/react/tests/focus-place.tsx --target web \
//                 -o build/focus-react-web
const directory = path.resolve(process.env.BUILD_DIR ?? "build");
const fixtures = [
  ["focus-place-web", "own", "own"],
  ["focus-react-web", "a", "a"]
];
for (const [name] of fixtures) {
  assert.ok(
    existsSync(path.join(directory, `${name}.html`)),
    `Build the current ${name} fixture in ${directory} first`
  );
}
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
async function check(name, label, text) {
  const page = await browser.newPage();
  const errors = [];
  const lines = [];
  page.on("pageerror", (error) => errors.push(error.message));
  page.on("console", (message) => lines.push(message.text().trim()));
  await page.route("http://127.0.0.1/**", (route) => {
    const file = path.join(
      directory,
      path.basename(new URL(route.request().url()).pathname)
    );
    return existsSync(file)
      ? route.fulfill({ path: file })
      : route.fulfill({ status: 404 });
  });
  const until = async (line) => {
    const end = Date.now() + 30000;
    while (!lines.includes(line)) {
      assert.ok(Date.now() < end, `${line} is missing: ${JSON.stringify(lines)}`);
      await page.waitForTimeout(50);
    }
    await page.waitForTimeout(300);
  };
  await page.goto(`http://127.0.0.1/${name}.html`);
  const input = await page.context().newCDPSession(page);
  await until("draw 1");
  if (name === "focus-react-web") {
    const hints = await page.evaluate(() =>
      ["autocapitalize", "enterkeyhint"].map((hint) =>
        document.activeElement.getAttribute(hint)
      )
    );
    assert.deepEqual(hints, ["sentences", "done"]);
  }
  await page.keyboard.type("x");
  await input.send("Input.imeSetComposition", {
    text: "ni",
    selectionStart: 2,
    selectionEnd: 2
  });
  await until("draw 4");
  await input.send("Input.insertText", { text: "ni" });
  await page.keyboard.type("y");
  await page.waitForTimeout(300);
  const told = lines.filter((line) => /^(a|b|own|above|new) /.test(line));
  assert.ok(
    told.every((line) => line.startsWith(`${label} ${text}x`)),
    JSON.stringify(told)
  );
  assert.equal(told.at(-1), `${label} ${text}xniy`, JSON.stringify(told));
  assert.deepEqual(errors, []);
  await page.close();
}
try {
  for (const fixture of fixtures) {
    await check(...fixture);
  }
  console.log("Browser fields keep their focus, text and composition");
} finally {
  await browser.close();
}
