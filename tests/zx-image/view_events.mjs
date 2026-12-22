// Uses the page of view-events like a person does and checks what its handlers
// report: dialogs, popovers, pointer, wheel, keys, forms, focus and transitions.
import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { chromium } from "playwright-core";

const [directory] = process.argv.slice(2);
const types = {
  ".html": "text/html",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".wasm": "application/wasm"
};
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM });
try {
  const context = await browser.newContext({
    viewport: { width: 800, height: 700 },
    hasTouch: true
  });
  const page = await context.newPage();
  let lines = [];
  const failures = [];
  page.on("console", (message) =>
    message.type() === "error"
      ? failures.push(message.text())
      : lines.push(...message.text().split("\n").filter(Boolean))
  );
  page.on("pageerror", (error) => failures.push(error.message));
  await page.route("**/*", (route) => {
    const file = path.join(directory, new URL(route.request().url()).pathname);
    return fs.existsSync(file)
      ? route.fulfill({
          path: file,
          contentType: types[path.extname(file)] ?? "application/octet-stream"
        })
      : route.fulfill({ status: 204 });
  });
  // Runs ACTION, then returns what the handlers named here reported.
  const reports = async (names, action) => {
    lines = [];
    await action();
    await page.waitForTimeout(150);
    assert.deepEqual(failures, []);
    return lines
      .map((line) => {
        const name = names.find((name) => line.startsWith(name + " "));
        return name && [name, JSON.parse(line.slice(name.length + 1))];
      })
      .filter(Boolean);
  };
  const names = (list) => list.map(([name]) => name);
  const box = (id) => page.locator("#" + id).boundingBox();
  const click = async (id, options) => {
    const { x, y, width, height } = await box(id);
    await page.mouse.click(x + width / 2, y + height / 2, options);
  };
  const shown = (id) => page.locator("#" + id).count();
  const active = () => page.evaluate(() => document.activeElement?.id);
  const modifiers = (event) => [event.shiftKey, event.ctrlKey, event.altKey];

  await page.goto("http://127.0.0.1/index.html");
  await page.locator("#rich").waitFor({ state: "attached" });
  assert.equal(await page.title(), "first title");

  // Red, green, blue and half transparent quarters: one cropped, one in a colour.
  const colours = async (id) => {
    const { x, y } = await box(id);
    const shot = (await page.screenshot()).toString("base64");
    return page.evaluate(
      async ([shot, x, y]) => {
        const image = new Image();
        image.src = "data:image/png;base64," + shot;
        await image.decode();
        const canvas = new OffscreenCanvas(image.width, image.height);
        const context = canvas.getContext("2d");
        context.drawImage(image, 0, 0);
        return [16, 48].flatMap((dy) =>
          [16, 48].map((dx) =>
            [...context.getImageData(x + dx, y + dy, 1, 1).data].slice(0, 3).join()
          )
        );
      },
      [shot, x, y]
    );
  };
  while ((await colours("crop"))[0] === "255,255,255") {
    await page.waitForTimeout(50);
  }
  assert.deepEqual(await colours("crop"), Array(4).fill("0,255,0"));
  assert.deepEqual(await colours("tinted"), [
    ...Array(3).fill("51,102,153"),
    "153,178,204"
  ]);

  // A dialog takes the focus, keeps it, closes and gives it back.
  await reports([], () => click("open"));
  assert.equal(await active(), "inside");
  await page.keyboard.press("Tab");
  assert.equal(await active(), "close");
  await page.keyboard.press("Tab");
  assert.equal(await active(), "inside");
  assert.deepEqual(
    await reports(["cancel", "wheel", "document"], async () => {
      await page.mouse.move(300, 130);
      await page.mouse.wheel(0, 30);
      await page.keyboard.press("Shift+Escape");
      await page.keyboard.press("Escape");
    }).then(names),
    // The page keeps the dialog when it handles Escape itself.
    ["document", "document", "document", "cancel"]
  );
  assert.equal(await active(), "open");
  await reports([], () => click("open"));
  assert.deepEqual(await reports(["cancel"], () => page.mouse.click(300, 130)), [
    ["cancel", 1]
  ]);
  assert.equal(await shown("dialog"), 0);

  // A popover opens under its anchor and closes from the keyboard and outside.
  await reports([], () => click("anchor"));
  assert.deepEqual(await box("popover"), { x: 110, y: 34, width: 200, height: 80 });
  assert.deepEqual(await reports(["dismiss"], () => page.keyboard.press("Escape")), [
    ["dismiss", 1]
  ]);
  await reports([], () => click("anchor"));
  assert.deepEqual(
    names(await reports(["dismiss", "down"], () => page.mouse.click(100, 130))),
    ["dismiss", "down"]
  );
  assert.equal(await shown("popover"), 0);

  await reports([], () => click("watch"));
  assert.deepEqual(await reports(["outside"], () => click("watched")), []);
  assert.deepEqual(await reports(["outside"], () => page.mouse.click(700, 600)), [
    ["outside", 1]
  ]);
  await reports([], () => click("layer"));
  assert.deepEqual(await reports(["ported"], () => click("ported")), [["ported", 1]]);
  assert.equal(await page.title(), "second title");

  const right = await reports(["context", "down", "up"], () =>
    click("context", { button: "right" })
  );
  assert.deepEqual(names(right), ["context", "up"]);
  for (const [, event] of right) {
    assert.deepEqual([event.clientX, event.clientY, event.button], [100, 130, 2]);
  }

  // Handlers see how far the wheel turned, where, and with which keys.
  const wheel = async (dx, dy, key) => {
    const found = await reports(["wheel"], async () => {
      await page.mouse.move(300, 130);
      if (key) {
        await page.keyboard.down(key);
      }
      await page.mouse.wheel(dx, dy);
      await page.waitForTimeout(50);
      if (key) {
        await page.keyboard.up(key);
      }
    });
    assert.equal(found.length, 1);
    const [[, event]] = found;
    assert.deepEqual([event.clientX, event.clientY], [300, 130]);
    return [event.deltaX, event.deltaY, ...modifiers(event)];
  };
  assert.deepEqual(await wheel(0, 40), [0, 40, false, false, false]);
  assert.deepEqual(await wheel(25, 0), [25, 0, false, false, false]);
  assert.deepEqual(await wheel(0, 40, "Shift"), [0, 40, true, false, false]);
  assert.deepEqual(await wheel(0, 40, "Control"), [0, 40, false, true, false]);
  assert.deepEqual(await wheel(0, 40, "Alt"), [0, 40, false, false, true]);
  // The browser may zoom with Control unless a handler takes the wheel.
  const prevented = (x, y) =>
    page.evaluate(
      ([clientX, clientY]) =>
        !document.elementFromPoint(clientX, clientY).dispatchEvent(
          new WheelEvent("wheel", {
            bubbles: true,
            cancelable: true,
            ctrlKey: true,
            deltaY: 40,
            clientX,
            clientY
          })
        ),
      [x, y]
    );
  assert.equal(await prevented(300, 130), true);
  assert.equal(await prevented(700, 600), false);
  assert.equal((await box("open")).y, 0);
  await reports([], () => click("unhandled"));
  assert.deepEqual(await wheel(0, 50), [0, 50, false, false, false]);
  assert.equal((await box("open")).y, -50);
  await page.mouse.wheel(0, -50);
  assert.equal(
    (
      await reports(["scroll"], async () => {
        await page.mouse.move(100, 310);
        await page.mouse.wheel(0, 60);
      })
    ).length,
    1
  );
  assert.equal((await box("open")).y, 0);

  // A sideways wheel moves only what can scroll sideways.
  const left = (await box("wide-content")).x;
  await reports([], async () => {
    await page.mouse.move(100, 520);
    await page.mouse.wheel(45, 0);
  });
  assert.equal((await box("wide-content")).x, left - 45);
  assert.equal((await box("open")).y, 0);

  // A click focuses what can have the focus; keys go there and then outwards.
  await reports([], () => click("keys"));
  const press = async (key) =>
    (await reports(["key", "document"], () => page.keyboard.press(key))).map(
      ([name, event]) => name + " " + event.key
    );
  assert.deepEqual(await press("x"), ["key x"]);
  for (const key of [
    ...["y", "Enter", "F2", "ArrowLeft", "Escape", "Shift", "Control", "Alt"],
    ...["AltGraph", "Meta", "CapsLock"]
  ]) {
    assert.deepEqual(await press(key), ["key " + key, "document " + key]);
  }
  assert.deepEqual((await press("Control+/")).slice(-2), ["key /", "document /"]);
  assert.deepEqual((await press("Meta+k")).slice(-2), ["key k", "document k"]);

  // A click between two handlers' elements focuses the inner one.
  assert.deepEqual(
    await reports(["area", "area-input", "area-key"], async () => {
      await click("area-field");
      await page.keyboard.type("m/");
    }),
    [
      ["area", 1],
      ["area-key", "m"],
      ["area-input", "m"],
      ["area-key", "/"]
    ]
  );
  assert.deepEqual(
    await reports(["row-key", "area-key"], async () => {
      await click("area-row");
      await page.keyboard.press("n");
    }),
    [["row-key", "n"]]
  );

  // Text fields, composition and the submit button.
  const field = () =>
    page.evaluate(() => {
      const { value, selectionStart, selectionEnd } = document.querySelector("#name");
      return [value, selectionStart, selectionEnd];
    });
  assert.deepEqual(
    names(
      await reports(["input"], async () => {
        await click("name");
        await page.keyboard.press("End");
        await page.keyboard.type("ab");
        await page.keyboard.press("Shift+Home");
      })
    ),
    ["input", "input"]
  );
  assert.deepEqual(await field(), ["givenab", 0, 7]);
  const devtools = await context.newCDPSession(page);
  assert.deepEqual(
    await reports(["input"], async () => {
      await page.keyboard.press("End");
      await devtools.send("Input.imeSetComposition", {
        text: "か",
        selectionStart: 1,
        selectionEnd: 1
      });
      await devtools.send("Input.insertText", { text: "漢" });
    }),
    [["input", "givenab漢"]]
  );
  assert.deepEqual(await reports(["submit"], () => page.keyboard.press("Enter")), [
    ["submit", "object"]
  ]);
  assert.deepEqual(names(await reports(["blur", "submit"], () => click("send"))), [
    "blur",
    "submit"
  ]);

  // A press on nothing focusable takes the focus and closes a phone's keyboard.
  await reports([], () => click("name"));
  assert.equal(await active(), "name");
  assert.deepEqual(
    names(await reports(["blur", "document"], () => page.mouse.click(700, 600))),
    ["blur"]
  );
  assert.notEqual(await active(), "name");
  await reports([], () => click("name"));
  assert.deepEqual(names(await reports(["blur"], () => click("context"))), ["blur"]);
  await reports([], () => click("keys"));
  await reports([], () => page.mouse.click(700, 600));
  assert.deepEqual(await press("x"), ["document x"]);

  const box_state = (id) =>
    page.evaluate((id) => {
      const { checked, indeterminate } = document.getElementById(id);
      return [checked, indeterminate];
    }, id);
  assert.deepEqual(await box_state("mixed"), [false, true]);
  assert.deepEqual(await reports(["mixed"], () => click("mixed")), [["mixed", true]]);
  assert.deepEqual(await box_state("mixed"), [true, false]);
  assert.deepEqual(await box_state("ticked"), [true, false]);
  assert.deepEqual(await reports(["ticked"], () => click("ticked")), [
    ["ticked", false]
  ]);
  assert.deepEqual(await reports(["ref"], () => click("held")), [["ref", "held"]]);

  // Only a named view that changed reports the transition.
  assert.deepEqual(await reports(["transition"], () => click("move")), [
    ["transition", [{ name: "slide" }, ["forward"]]]
  ]);
  assert.deepEqual([await active(), (await field())[1]], ["name", 1]);

  const written = await reports(["rich"], async () => {
    const { x, y, height } = await box("rich");
    await page.mouse.click(x + 20, y + height / 2);
    await page.keyboard.press("Control+End");
    await page.keyboard.type("!q");
    await page.keyboard.press("Shift+ArrowLeft");
    await page.keyboard.press("Control+b");
  });
  assert.match(written.at(-1)[1], /alpha \*\*beta\*\* gamma!\*\*q\*\*$/);

  const touch = (type, ...points) =>
    devtools.send("Input.dispatchTouchEvent", {
      type,
      touchPoints: points.map((x, id) => ({ x, y: 130, id }))
    });
  const drag = async (x, from, to) => {
    const at = (y) => [{ x, y, id: 0 }];
    const send = (type, touchPoints) =>
      devtools.send("Input.dispatchTouchEvent", { type, touchPoints });
    await send("touchStart", at(from));
    for (let step = 1; step <= 4; step++) {
      await send("touchMove", at(from + ((to - from) * step) / 4));
    }
    await send("touchEnd", []);
  };
  // A finger scrolls; it does not turn the wheel.
  assert.deepEqual(await reports(["wheel"], () => drag(390, 150, 110)), []);
  const finger = await reports(["scroll", "wheel"], () => drag(100, 340, 300));
  assert(finger.length > 0 && names(finger).every((name) => name === "scroll"));

  const pinch = await reports(["pinch"], async () => {
    await touch("touchStart", 290);
    await touch("touchStart", 290, 310);
    await touch("touchMove", 270, 330);
    await touch("touchEnd");
  });
  assert.deepEqual([pinch[0][1].phase, pinch.at(-1)[1].phase], ["start", "end"]);
  assert.equal(pinch.at(-1)[1].scale, 3);
} finally {
  await browser.close();
}
