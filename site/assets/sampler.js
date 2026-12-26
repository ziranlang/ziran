(() => {
  // Source snapshots from examples/core, keyed by directory and entry file.
  const sources = {
    color: {
      "main.ts":
        'import { print } from "ziran";\nimport { rgb } from "ziran/color/rgb.ts";\n\nexport function main() {\n  const accent = rgb(255, 0, 128);\n  print(accent);\n}',
      "main.js":
        'import { print } from "ziran";\nimport { rgb } from "ziran/color/rgb.ts";\n\nexport function main() {\n  const accent = rgb(255, 0, 128);\n  print(accent);\n}',
      "main.py":
        'import colorsys\n\nh, s, v = colorsys.rgb_to_hsv(1.0, 0.0, 128 / 255)\nr, g, b = colorsys.hsv_to_rgb(h, s, v)\ndigits = "0123456789abcdef"\n\ndef hex2(channel):\n    value = int(round(channel * 255))\n    return digits[value // 16] + digits[value % 16]\n\nprint("#" + hex2(r) + hex2(g) + hex2(b))',
      "main.lua": 'local color = require("color.rgb")\n\nprint(color.rgb(255, 0, 128))',
      "Main.java":
        "import ziran.Color;\n\npublic class Main {\n    public static void main(String[] args) {\n        System.out.println(Color.rgb(255, 0, 128));\n    }\n}",
      "main.c":
        '#include <zx.h>\n\nint main(void) {\n  Value rgb = zx_import("ziran/color/rgb.ts", "rgb");\n  zxv_print(zx_call(rgb, 255, 0, 128));\n  return 0;\n}'
    },
    time: {
      "main.ts":
        'import { print } from "ziran";\nimport { calendarDate, dayOrdinal } from "ziran/time/calendar.ts";\n\nexport function main() {\n  const day = dayOrdinal(20240228);\n  print(calendarDate(day + 1));\n  print(calendarDate(day + 2));\n}',
      "main.js":
        'import { print } from "ziran";\nimport { calendarDate, dayOrdinal } from "ziran/time/calendar.ts";\n\nexport function main() {\n  const day = dayOrdinal(20240228);\n  print(calendarDate(day + 1));\n  print(calendarDate(day + 2));\n}',
      "main.py":
        'from datetime import date, timedelta\n\nday = date(2024, 2, 28)\nprint((day + timedelta(days=1)).strftime("%Y%m%d"))\nprint((day + timedelta(days=2)).strftime("%Y%m%d"))',
      "main.lua":
        'local calendar = require("time.calendar")\n\nlocal day = calendar.dayOrdinal(20240228)\nprint(calendar.calendarDate(day + 1))\nprint(calendar.calendarDate(day + 2))',
      "Main.java":
        "import ziran.Time;\n\npublic class Main {\n    public static void main(String[] args) {\n        int day = Time.dayOrdinal(20240228);\n        System.out.println(Time.calendarDate(day + 1));\n        System.out.println(Time.calendarDate(day + 2));\n    }\n}",
      "main.c":
        '#include <zx.h>\n\nint main(void) {\n  Value ordinal = zx_import("ziran/time/calendar.ts", "dayOrdinal");\n  Value calendar = zx_import("ziran/time/calendar.ts", "calendarDate");\n  double day = zx_number(zx_call(ordinal, 20240228));\n  zxv_print(zx_call(calendar, day + 1));\n  zxv_print(zx_call(calendar, day + 2));\n  return 0;\n}'
    },
    csv: {
      "main.ts":
        'import { print } from "ziran";\nimport { parse, format } from "ziran/csv/csv.ts";\n\nexport function main() {\n  const rows = parse(\'city,region\\n"Lima, Peru",PE\', ",");\n  print(rows[1][0]);\n  print(format(rows, "|"));\n}',
      "main.js":
        'import { print } from "ziran";\nimport { parse, format } from "ziran/csv/csv.ts";\n\nexport function main() {\n  const rows = parse(\'city,region\\n"Lima, Peru",PE\', ",");\n  print(rows[1][0]);\n  print(format(rows, "|"));\n}',
      "main.py":
        "import csv\n\nrows = list(csv.reader(['city,region', '\"Lima, Peru\",PE']))\nprint(rows[1][0])\nfor row in rows:\n    print(\"|\".join(row))",
      "main.lua":
        'local csv = require("csv.csv")\n\nlocal rows = csv.parse(\'city,region\\n"Lima, Peru",PE\', ",")\nprint(rows[2][1])\nprint(csv.format(rows, "|"))',
      "Main.java":
        'import ziran.Csv;\n\npublic class Main {\n    public static void main(String[] args) {\n        var rows = Csv.parse("city,region\\n\\"Lima, Peru\\",PE", ",");\n        System.out.println(rows[1][0]);\n        System.out.println(Csv.format(rows, "|"));\n    }\n}',
      "main.c":
        '#include <zx.h>\n\nint main(void) {\n  Value parse = zx_import("ziran/csv/csv.ts", "parse");\n  Value format = zx_import("ziran/csv/csv.ts", "format");\n  Value rows = zx_call(parse, "city,region\\n\\"Lima, Peru\\",PE", ",");\n  zxv_print(zx_get(zx_get(rows, 1), 0));\n  zxv_print(zx_call(format, rows, "|"));\n  return 0;\n}'
    }
  };
  const languages = {
    ts: ["TypeScript", "main.ts", "typescript"],
    js: ["JavaScript", "main.js", "javascript"],
    python: ["Python", "main.py", "python"],
    lua: ["Lua", "main.lua", "lua"],
    java: ["Java", "Main.java", "java"],
    c: ["C99", "main.c", "c"]
  };
  const outputs = {
    color: "#ff0080",
    time: "20240229\n20240301",
    csv: "Lima, Peru\ncity|region\nLima, Peru|PE"
  };
  const root = document.querySelector(".sampler");
  root.innerHTML = `
<div class="sample-head"><label for="sample-task">Code explorer</label><select id="sample-task"><option value="color">RGB to hex</option><option value="time">Leap day</option><option value="csv">Read CSV</option></select></div>
<div class="sample-langs" role="radiogroup" aria-label="Source language">${Object.entries(
    languages
  )
    .map(
      ([id, [name]]) =>
        `<label><input type="radio" name="sample-language" value="${id}"><span>${name}</span></label>`
    )
    .join("")}</div>
<div class="sample-panes"><div><div class="sample-file"><a></a><button type="button">Copy source</button></div>
<pre tabindex="0" aria-label="Source code"><code></code></pre></div>
<details class="compare"><summary>Compare languages</summary>
<select aria-label="Comparison language">${Object.entries(languages)
    .map(([id, [name]]) => `<option value="${id}">${name}</option>`)
    .join("")}</select>
<pre tabindex="0" aria-label="Comparison source"><code></code></pre></details></div>
<div class="sample-result"><div class="sample-label">Expected output</div><samp></samp><details><summary>Run locally</summary><div class="sample-file"><span>Terminal</span><button type="button">Copy command</button></div>
<code class="sample-run"></code></details></div>
<div class="sample-links"><a></a><a></a></div><span class="sample-status" role="status"></span>`;
  const picker = root.querySelector("select");
  const comparison = root.querySelector(".compare select");
  const alternate = root.querySelector(".compare code");
  comparison.value = "python";
  if (
    root.matches(".examples-title + .sampler") &&
    matchMedia("(min-width: 960px)").matches
  ) {
    root.querySelector(".compare").open = true;
  }
  const inputs = [...root.querySelectorAll("input")];
  const source = root.querySelector("pre code");
  const run = root.querySelector(".sample-run");
  const [fileLink, coverage, guide] = root.querySelectorAll("a");
  const status = root.querySelector("[role=status]");
  const key = "ziran-example-language";
  const taskKey = "ziran-example-task";
  let revision = 0;
  function update() {
    revision++;
    const task = picker.value;
    const lang = inputs.find((input) => input.checked).value;
    const [name, file, grammar] = languages[lang];
    const path = `examples/core/${task}/${file}`;
    fileLink.href = `https://git.waozi.xyz/ziran/ziran/src/branch/master/${path}`;
    fileLink.textContent = `${task}/${file} ↗`;
    source.textContent = sources[task][file];
    source.className = `language-${grammar}`;
    window.Prism?.highlightElement(source);
    for (const option of comparison.options) {
      option.disabled = option.value === lang;
    }
    if (comparison.value === lang) {
      comparison.value = lang === "python" ? "ts" : "python";
    }
    const [, otherFile, otherGrammar] = languages[comparison.value];
    alternate.textContent = sources[task][otherFile];
    alternate.className = `language-${otherGrammar}`;
    window.Prism?.highlightElement(alternate);
    run.textContent = `./ziran run ${path}`;
    const output = root.querySelector("samp");
    output.textContent = outputs[task];
    output.style.setProperty("--swatch", task === "color" ? outputs[task] : "");
    output.classList.toggle("has-swatch", task === "color");
    coverage.textContent = `${name} support →`;
    coverage.href = `coverage/${grammar}.html`;
    guide.textContent = `${{ color: "Color", time: "Time", csv: "CSV" }[task]} module →`;
    guide.href = `core/${task}.html`;
    for (const [selector, text] of [
      ["[data-command]", run.textContent],
      ["[data-check]", `./ziran check ${path}\n${run.textContent}`],
      [
        "[data-build]",
        `./ziran build ${path} -o build/sample.zx\n./ziran run build/sample.zx`
      ]
    ]) {
      const node = document.querySelector(selector);
      if (node) {
        node.textContent = text;
        node.className = "language-sh";
        window.Prism?.highlightElement(node);
      }
    }
    status.textContent = `${name}, ${file}. Expected output: ${outputs[task]}`;
  }
  function restore() {
    let saved, task;
    try {
      saved = localStorage.getItem(key);
      task = localStorage.getItem(taskKey);
    } catch {
      /* Storage is optional. */
    }
    if (saved === "tsx") {
      saved = "ts";
    }
    (inputs.find((input) => input.value === saved) || inputs[0]).checked = true;
    picker.value = Object.hasOwn(sources, task) ? task : "color";
    update();
  }
  root.addEventListener("change", () => {
    update();
    try {
      localStorage.setItem(key, inputs.find((input) => input.checked).value);
      localStorage.setItem(taskKey, picker.value);
    } catch {
      /* Keep the current selection in memory. */
    }
  });
  window.addEventListener("pageshow", (event) => {
    if (event.persisted) {
      restore();
    }
  });
  restore();
  for (const [index, button] of [...root.querySelectorAll("button")].entries()) {
    const original = button.textContent;
    const node = index ? run : source;
    let timer;
    root.addEventListener("change", () => {
      clearTimeout(timer);
      button.textContent = original;
    });
    button.onclick = async () => {
      const before = revision;
      try {
        await navigator.clipboard.writeText(node.textContent);
        if (before !== revision) {
          return;
        }
        button.textContent = "Copied ✓";
        status.textContent = original.slice(5) + " copied";
      } catch {
        if (before !== revision) {
          return;
        }
        window.getSelection().selectAllChildren(node);
        button.textContent = "Selected · copy manually";
        status.textContent = button.textContent;
      }
      clearTimeout(timer);
      timer = setTimeout(() => (button.textContent = original), 2000);
    };
  }
})();
