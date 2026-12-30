import { strict as assert } from "node:assert";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { chromium, type Locator, type Page } from "playwright-core";
import { freezeUICompiler } from "../freeze.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const target = "http://127.0.0.1/";

async function bounds(element: Locator) {
  const box = await element.boundingBox();
  assert.ok(box && box.width > 0 && box.height > 0);
  return box;
}

async function pointer(page: Page, element: Locator, fraction = 0.5) {
  // The painted surface owns pointer capture. Click through the control's
  // reported bounds to check that semantics and CUI hit testing agree.
  const box = await bounds(element);
  await page.mouse.click(box.x + box.width * fraction, box.y + box.height / 2);
}

function painted([x, y, width, height]: number[]) {
  const canvas = document.querySelector<HTMLCanvasElement>("#ziran-ui")!;
  const scale = canvas.width / canvas.clientWidth;
  const copy = new OffscreenCanvas(Math.max(1, width), Math.max(1, height));
  const context = copy.getContext("2d")!;
  context.drawImage(
    canvas,
    x * scale,
    y * scale,
    width * scale,
    height * scale,
    0,
    0,
    copy.width,
    copy.height
  );
  return [...context.getImageData(0, 0, copy.width, copy.height).data];
}

async function activate(element: Locator) {
  await element.evaluate((node: HTMLElement) => node.click());
}

async function focused(element: Locator) {
  await element
    .page()
    .waitForFunction(
      (node) => document.activeElement === node,
      await element.elementHandle()
    );
}

function cases(page: Page) {
  const surface = page.locator("#console");
  const title = surface.getByRole("heading", { name: "Recording", level: 1 });
  const name = surface.getByRole("textbox", { name: "Series name" });
  const notes = surface.getByRole("textbox", { name: "Notes" });
  const gain = surface.getByRole("slider", { name: "Gain" });
  const button = (name: string) => surface.getByRole("button", { name, exact: true });
  const history = surface.getByRole("img", { name: "History" });
  const dialog = surface.getByRole("dialog", { name: "Clear samples?" });
  const ready = (label: string) => page.getByText(label, { exact: true }).waitFor();
  async function changeTheme(trigger: (element: Locator) => Promise<void>) {
    const [light] = await page.evaluate(painted, [1, 1, 1, 1]);
    await trigger(button("Theme"));
    await page.waitForFunction(
      ([light, read]) => new Function(`return ${read}`)()([1, 1, 1, 1])[0] < light - 80,
      [light, painted.toString()] as const
    );
  }
  const probes: [string, string, () => Promise<void>][] = [
    [
      "create",
      "independent-surfaces",
      async () => {
        assert.equal(await surface.count(), 1);
        assert.equal(await page.locator("#monitor").count(), 1);
        await notes.fill("abc");
        await ready("Notes 3");
        assert.equal(await name.inputValue(), "");
      }
    ],
    [
      "view",
      "rgba-resize",
      async () => {
        await page.setViewportSize({ width: 480, height: 640 });
        await page.waitForFunction(
          () =>
            document.querySelector("#console")?.getBoundingClientRect().width === 480
        );
        assert.equal((await bounds(notes)).width, 448);
        assert.equal(await surface.getByRole("img").count(), 1);
      }
    ],
    ["view", "theme-repaints-surface", () => changeTheme(activate)],
    [
      "column",
      "padding-and-vertical-gap",
      async () => {
        const first = await bounds(name),
          second = await bounds(notes);
        assert.equal(first.x, 16);
        assert.equal(second.x, first.x);
        assert.equal(second.y - first.y - first.height, 8);
      }
    ],
    [
      "row",
      "horizontal-button-gap",
      async () => {
        const first = await bounds(button("Record")),
          second = await bounds(button("Clear"));
        assert.equal(first.y, second.y);
        assert.equal(second.x - first.x - first.width, 10);
      }
    ],
    [
      "heading",
      "level-one-heading",
      async () => {
        assert.equal(await title.count(), 1);
        assert.equal((await bounds(title)).y, 16);
      }
    ],
    [
      "text",
      "live-sample-count",
      async () => {
        await ready("Samples 3 at 25");
        await activate(button("Record"));
        await ready("Samples 4 at 25");
        assert.equal(await page.getByText("Samples 3 at 25").count(), 0);
      }
    ],
    [
      "button",
      "pointer-hit-and-release",
      async () => {
        await pointer(page, button("Record"));
        await ready("Samples 4 at 25");
      }
    ],
    [
      "button",
      "keyboard-activation",
      async () => {
        await button("Record").focus();
        await page.keyboard.press("Enter");
        await ready("Samples 4 at 25");
        await page.keyboard.press("Space");
        await ready("Samples 5 at 25");
        // Move CUI's pointer focus elsewhere, then focus the semantic button.
        await changeTheme((theme) => pointer(page, theme));
        await button("Record").focus();
        await focused(button("Record"));
        await page.keyboard.press("Enter");
        await ready("Samples 6 at 25");
      }
    ],
    [
      "input",
      "single-line-rename",
      async () => {
        await pointer(page, name);
        await focused(name);
        await page.keyboard.insertText("Árbol");
        await page.keyboard.press("Enter");
        await surface.getByRole("img", { name: "Árbol" }).waitFor();
        assert.equal(await name.inputValue(), "Árbol");
      }
    ],
    [
      "textarea",
      "multiline-keyboard-and-selection",
      async () => {
        await pointer(page, notes);
        await focused(notes);
        await page.keyboard.insertText("🥥á");
        await page.keyboard.press("Enter");
        await page.keyboard.insertText("next");
        await ready("Notes 8");
        await page.keyboard.press("Shift+ArrowLeft");
        await page.keyboard.insertText("w!");
        await ready("Notes 9");
        assert.equal(await notes.inputValue(), "🥥á\nnexw!");
        assert.equal((await bounds(notes)).height, 90);
      }
    ],
    [
      "textarea",
      "reverse-multilingual-replacement",
      async () => {
        const prefix = "abé界🥥\n".repeat(512);
        const selected = "e\u0301😀世界";
        const suffix = "\nסוף";
        await notes.focus();
        await notes.evaluate(
          (node: HTMLTextAreaElement, value) => {
            node.value = value;
            node.dispatchEvent(new Event("input", { bubbles: true }));
          },
          prefix + selected + suffix
        );
        await ready(`Notes ${prefix.length + selected.length + suffix.length}`);
        await notes.evaluate(
          (node: HTMLTextAreaElement, [a, b]) => {
            node.setSelectionRange(a, b, "backward");
          },
          [prefix.length, prefix.length + selected.length]
        );
        await page.keyboard.insertText("改🥥");
        const expected = prefix + "改🥥" + suffix;
        await ready(`Notes ${expected.length}`);
        assert.equal(await notes.inputValue(), expected);
        assert.equal(
          await notes.evaluate((node: HTMLTextAreaElement) => node.selectionStart),
          prefix.length + 3
        );
      }
    ],
    [
      "textarea",
      "long-utf8-value",
      async () => {
        const value = "café\n".repeat(900);
        // Chromium may emit a separate edit for each pasted line.
        await notes.fill(value, { timeout: 30000 });
        await ready(`Notes ${value.length}`);
        assert.equal(await notes.inputValue(), value);
      }
    ],
    [
      "input",
      "tab-between-fields",
      async () => {
        await pointer(page, name);
        await focused(name);
        await page.keyboard.press("Tab");
        await focused(notes);
        await page.keyboard.press("Shift+Tab");
        await focused(name);
      }
    ],
    [
      "slider",
      "pointer-updates-range",
      async () => {
        await pointer(page, gain, 0.5);
        await ready("Samples 3 at 50");
        assert.equal(await gain.inputValue(), "50");
      }
    ],
    [
      "slider",
      "range-and-keyboard",
      async () => {
        assert.equal(await gain.getAttribute("min"), "0");
        assert.equal(await gain.getAttribute("max"), "100");
        await gain.focus();
        await page.keyboard.press("ArrowRight");
        await ready("Samples 3 at 26");
        assert.equal(await gain.inputValue(), "26");
      }
    ],
    [
      "slider",
      "assistive-range-change",
      async () => {
        await gain.evaluate((node: HTMLInputElement) => {
          node.value = "70";
          node.dispatchEvent(new Event("input", { bubbles: true }));
        });
        await ready("Samples 3 at 70");
      }
    ],
    [
      "slider",
      "assistive-edit-before-key-step",
      async () => {
        await gain.focus();
        await gain.evaluate((node: HTMLInputElement) => {
          node.value = "70";
          node.dispatchEvent(new Event("input", { bubbles: true }));
        });
        // The browser owns arrow stepping on semantic range inputs.
        await page.keyboard.press("ArrowRight");
        await ready("Samples 3 at 71");
        assert.equal(await gain.inputValue(), "71");
        const { x, y, width, height } = await bounds(gain);
        // The fill should cross the midpoint and stop before the right end.
        await page.waitForFunction(
          ([box, read]) => {
            const [x, y, w, h] = box;
            const pixel = new Function(`return ${read}`)();
            const brightness = (fraction: number) => {
              const [r, g, b] = pixel([x + w * fraction, y + h / 2, 1, 1]);
              return (r + g + b) / 3;
            };
            return (
              Math.abs(brightness(0.1) - brightness(0.6)) < 10 &&
              brightness(0.6) + 40 < brightness(0.9)
            );
          },
          [[x, y, width, height], painted.toString()] as const
        );
      }
    ],
    [
      "dialog",
      "modal-action-and-return-focus",
      async () => {
        await name.focus();
        await activate(button("Clear"));
        await dialog.waitFor();
        assert.equal(await dialog.getAttribute("aria-modal"), "true");
        assert.equal(await button("Record").count(), 0);
        await focused(button("Close"));
        await activate(button("Confirm"));
        await ready("Samples 0 at 25");
        await focused(button("Clear"));
      }
    ],
    [
      "dialog",
      "close-preserves-values",
      async () => {
        await pointer(page, button("Clear"));
        await dialog.waitFor();
        await activate(button("Close"));
        await ready("Samples 3 at 25");
        assert.equal(await dialog.count(), 0);
      }
    ],
    [
      "dialog",
      "keyboard-dismissal",
      async () => {
        await activate(button("Clear"));
        await focused(button("Close"));
        await page.keyboard.press("Tab");
        await focused(button("Confirm"));
        await page.keyboard.press("Escape");
        await ready("Samples 3 at 25");
        await focused(button("Clear"));
      }
    ],
    [
      "lineChart",
      "named-plot-with-painted-series",
      async () => {
        const box = await bounds(history);
        assert.equal(box.height, 120);
        await page.waitForFunction(
          ([{ x, y, width, height }, read]) => {
            const data = new Function(`return ${read}`)()([x, y, width, height]);
            let colored = 0;
            for (let i = 0; i < data.length; i += 4) {
              if (
                Math.max(data[i], data[i + 1], data[i + 2]) -
                  Math.min(data[i], data[i + 1], data[i + 2]) >
                  45 &&
                data[i + 3] > 0
              ) {
                colored++;
              }
            }
            return colored > 100;
          },
          [box, painted.toString()] as const
        );
      }
    ]
  ];
  return { title, probes };
}

export async function cui(
  reference: { sources: { sha256: string }[]; features: { id: string }[] },
  scratch: string,
  env: NodeJS.ProcessEnv
) {
  const frozen = freezeUICompiler("cui", root, scratch, env);
  const bindings = fs.readFileSync(path.join(root, "modules/cui/cui.c"), "utf8");
  assert.equal(
    createHash("sha256").update(bindings).digest("hex"),
    reference.sources[0].sha256
  );
  assert.deepEqual(
    [...bindings.matchAll(/zxv_export\(\s*"(\w+)"/g)].map((match) => match[1]).sort(),
    reference.features
      .map((feature) => feature.id)
      .filter((id) => !id.startsWith("upstream/"))
      .sort()
  );
  const native = execFileSync("python3", ["tests/coverage/cui/native.py"], {
    cwd: root,
    env,
    timeout: 120000,
    encoding: "utf8"
  });
  const features = new Set(reference.features.map(({ id }) => id));
  const results: {
    feature: string;
    id: string;
    status: "pass" | "fail";
    backends: Record<string, string>;
    detail?: string;
  }[] = [];
  for (const line of native.trim().split("\n")) {
    const [group, ...names] = line.split(/\s+/);
    assert.ok(names.length);
    for (const name of names) {
      const feature = `upstream/${name}`;
      assert.ok(features.has(feature), feature);
      results.push({
        feature,
        id: `${group}-${name}`,
        status: "pass",
        backends: { native: "pass" }
      });
    }
  }
  const dir = fs.mkdtempSync(path.join(scratch, "cui-"));
  execFileSync(
    frozen.compiler,
    [
      "build",
      "tests/coverage/cui/console.tsx",
      "--target",
      "web",
      "-o",
      path.join(dir, "console")
    ],
    { cwd: root, env: { ...env, ZIRAN_ROOT: root }, timeout: 180000 }
  );
  // Chromium's singleton socket must fit a Unix socket path even when
  // the managed scratch directory has a long absolute name.
  const fd =
    process.platform === "linux" && Buffer.byteLength(env.TMPDIR ?? "") > 55
      ? fs.openSync(dir, "r")
      : undefined;
  let browser;
  try {
    browser = await chromium.launch({
      executablePath:
        env.CHROMIUM ??
        execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
      env: fd === undefined ? env : { ...env, TMPDIR: `/proc/${process.pid}/fd/${fd}` },
      args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    });
    const page = await browser.newPage();
    page.setDefaultTimeout(5000);
    const errors: string[] = [];
    page.on("pageerror", (error) => errors.push(error.message));
    await page.route(target + "**", (route) => {
      const file = path.join(
        dir,
        path.basename(new URL(route.request().url()).pathname)
      );
      return fs.existsSync(file)
        ? route.fulfill({ path: file })
        : route.fulfill({ status: 404 });
    });
    const { title, probes } = cases(page);
    for (const [feature, id, probe] of probes) {
      errors.length = 0;
      await page.setViewportSize({ width: 640, height: 640 });
      await page.goto(target + "console.html");
      try {
        // The load event can precede Wasm startup and the first painted surface.
        // Keep the shorter interaction deadline for each probe below.
        await title.waitFor({ timeout: 30000 });
        await probe();
        assert.deepEqual(errors, []);
        results.push({
          feature,
          id,
          status: "pass" as const,
          backends: { browser: "pass" }
        });
      } catch (error) {
        const detail = [...errors, String(error)].join("\n").slice(0, 800);
        results.push({
          feature,
          id,
          status: "fail" as const,
          backends: { browser: "fail" },
          detail
        });
      }
    }
  } finally {
    try {
      await browser?.close();
    } finally {
      if (fd !== undefined) {
        fs.closeSync(fd);
      }
    }
  }
  return Object.assign(results, {
    measurement: frozen.finish([native, ...reference.sources.map((s) => s.sha256)])
  });
}
