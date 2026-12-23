/* Records from Chromium where the caret stands in mixed text, where a click puts it and
 * what a selection covers. Run from the root:
 * tools/private-app node tests/ui/bidi_carets.mjs > tests/ui/bidi_carets.txt */
import { chromium } from "playwright-core";

const CELL = 12,
  WIDTH = 480;
const cases = [
  ["ltr", "ab"],
  ["ltr", "אבג"],
  ["rtl", "אבג"],
  ["rtl", "abc"],
  ["ltr", "ab אבג cd"],
  ["rtl", "אב abc גד"],
  ["ltr", "ab אב 12 גד!"],
  ["rtl", "אב 12 cd!"],
  ["ltr", "אב (cd) 3"],
  ["rtl", "ab (גד) 3"],
  ["ltr", "abאבcd"],
  ["rtl", "אבcdגד"],
  ["ltr", "12 אב"],
  ["rtl", "cd 12"],
  ["ltr", "אב 12"],
  ["auto", "אב cd"],
  ["auto", "cd אב"],
  ["auto", "12 אב!"]
];

const browser = await chromium.launch({
  executablePath: "/usr/bin/chromium",
  headless: true,
  args: ["--no-sandbox"]
});
const page = await browser.newPage({ viewport: { width: WIDTH + 40, height: 40 } });
/* Every letter of this font is as wide as the others. */
await page.setContent(`<style>
  body { margin: 0 }
  input { font: 20px/30px "Liberation Mono"; border: 0; padding: 0; width: ${WIDTH}px;
    outline: 0; caret-color: red; color: white; background: white }
</style><input id="field">`);

async function colors(y, step, from) {
  const png = await page.screenshot({ caret: "initial" });
  return page.evaluate(
    async ([url, y, step, from]) => {
      const picture = new Image();
      picture.src = url;
      await picture.decode();
      const canvas = new OffscreenCanvas(picture.width, picture.height).getContext(
        "2d"
      );
      canvas.drawImage(picture, 0, 0);
      const row = canvas.getImageData(0, y, picture.width, 1).data;
      const found = [];
      for (let x = from; x < picture.width; x += step) {
        const [red, green] = [row[4 * x], row[4 * x + 1]];
        found.push(red > 200 && green < 100 ? "caret" : red < 250 ? "selected" : "");
      }
      return found;
    },
    [`data:image/png;base64,${png.toString("base64")}`, y, step, from]
  );
}

const select = (from, to) =>
  page.evaluate(([from, to]) => field.setSelectionRange(from, to), [from, to]);

console.log(`Chromium ${browser.version()}. After the direction and the text come:
the cell in front of which the caret stands for each offset | the offset after a click into
the left and the right half of each cell | the selected cells for some parts of the text`);
for (const [direction, text] of cases) {
  const rtl = await page.evaluate(
    ([direction, text]) => {
      field.dir = direction;
      field.value = text;
      field.focus();
      return getComputedStyle(field).direction === "rtl";
    },
    [direction, text]
  );
  const left = rtl ? WIDTH - text.length * CELL : 0,
    carets = [],
    clicks = [],
    selected = [];
  for (let at = 0; at <= text.length; at++) {
    await select(at, at);
    const x = (await colors(15, 1, 0)).indexOf("caret");
    carets.push(Math.round((x - left) / CELL));
  }
  for (let half = 0; half < 2 * text.length; half++) {
    await page.mouse.click(left + (half * CELL) / 2 + 2, 15);
    clicks.push(await page.evaluate(() => field.selectionStart));
  }
  for (let from = 0; from < text.length; from += 2) {
    for (let to = from + 1; to <= text.length; to += 3) {
      await select(from, to);
      const cells = await colors(3, CELL, left + CELL / 2);
      const shown = cells.slice(0, text.length).map((cell) => (cell ? "x" : "."));
      selected.push(`${from}-${to}${shown.join("")}`);
    }
  }
  console.log(
    [direction, text, ...[carets, clicks, selected].map((l) => l.join(" "))].join("|")
  );
}
await browser.close();
