import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import { createRequire } from "node:module";
import { chromium } from "playwright-core";
import { inventory, packages } from "./inventory.ts";
import { probes, type Probe, type Language } from "./probes.ts";

const root = path.resolve(import.meta.dirname, "../../..");
const entry = path.join(root, "modules/terminal/xterm");
const cSupport = `#include <ziran_value.h>
#define get(obj,key) zxv_get(obj,zxv_string(key))
#define at(obj,n) zxv_get(obj,zxv_number(n))
static zx_value provide(zx_value link,zx_value args){return zxv_call1(at(args,1),zxv_list(link));}
static zx_value first_row(zx_value node) {
  zx_value rows=zxv_call0(at(get(node,"children"),0));
  zx_value spans=at(get(at(rows,0),"children"),0);
  return at(get(at(spans,0),"children"),0);
}
static zx_value capture(zx_value ctx,zx_value args) {
  zx_value take=at(ctx,2),value=at(args,0);
  if(zxv_equal(take,zxv_string("seen"))) {value=zxv_boolean(1);}
  else if(zxv_equal(take,zxv_string("args"))) {value=args;}
  else if(zxv_equal(take,zxv_string("second"))) {value=at(args,1);}
  else if(zxv_length(take)>6) {value=zxv_get(value,zxv_method1(take,"slice",zxv_number(6)));}
  zxv_set(at(ctx,0),at(ctx,1),value);
  return at(ctx,3);
}`;

function program(lang: Language, tests: Probe[], directory: string) {
  const names = tests.map((_, i) => "probe" + i);
  if (lang === "lua") {
    return (
      `local api=require("${path.relative(directory, entry)}")\nlocal observer=require("./observer.c")\n` +
      tests.map((p) => `do\n${p.body}\nend`).join("\n")
    );
  }
  if (lang === "ts") {
    return (
      `import {print} from 'ziran';\nimport {Terminal} from '${entry}';\n` +
      tests.map((p, i) => `function ${names[i]}(){\n${p.body}\n}`).join("\n") +
      `\nexport function main(){${names.map((n) => n + "();").join("\n")}}`
    );
  }
  return (
    cSupport +
    "\n" +
    tests
      .map((p, i) => `static void ${names[i]}(zx_value constructor){\n${p.body}\n}`)
      .join("\n") +
    `\nint main(void){zx_value constructor=zxv_import("${entry}","Terminal");\n${names.map((n) => n + "(constructor);").join("\n")}\nreturn 0;}`
  );
}

function referenceSource(tests: Probe[]) {
  return `const output=[];
 const frame=()=>new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>resolve())));
 function mouse(t,type,x,y){
  const screen=t.element.querySelector('.xterm-screen');
  const bounds=screen.getBoundingClientRect();
  screen.dispatchEvent(new MouseEvent(type,{view:window,clientX:bounds.x+(x+.5)*bounds.width/t.cols,clientY:bounds.y+(y+.5)*bounds.height/t.rows,button:0,buttons:type==='mousedown'?1:0,bubbles:true,cancelable:true}));
 }
 ${tests.map((p) => `{\n${p.body}\n}`).join("\n")}
 return output;`;
}

async function references(tests: Probe[], env: NodeJS.ProcessEnv) {
  const { Terminal } = createRequire(import.meta.url)("@xterm/headless");
  const headless = tests.filter((p) => !p.browser),
    ui = tests.filter((p) => p.browser);
  const first = await new Function(
    "Terminal",
    `return (async()=>{${referenceSource(headless)}})()`
  )(Terminal);
  const browser = await chromium.launch({
    executablePath:
      env.CHROMIUM ?? execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    env
  });
  try {
    const page = await browser.newPage();
    await page.addStyleTag({ path: path.join(packages, "xterm/css/xterm.css") });
    await page.addScriptTag({ path: path.join(packages, "xterm/lib/xterm.js") });
    const second = (await page.evaluate(
      `(async()=>{${referenceSource(ui)}})()`
    )) as any[];
    let a = 0,
      b = 0;
    return JSON.parse(
      JSON.stringify(
        tests.flatMap((p) =>
          p.features.map(() => (p.browser ? second[b++] : first[a++]))
        )
      )
    );
  } finally {
    await browser.close();
  }
}

export async function xterm(
  reference: unknown,
  scratch: string,
  env: NodeJS.ProcessEnv
) {
  const pinned = inventory();
  if (!isDeepStrictEqual(reference, pinned)) {
    throw Error("Installed xterm references do not match inventory.json");
  }
  const tests = probes("browser", pinned.features);
  const observed = new Set(tests.flatMap((p) => p.features.flat()));
  const missing = pinned.features.filter((f) => !observed.has(f.id));
  if (missing.length || observed.size !== pinned.features.length) {
    throw Error(`Inventory mismatch: ${missing.map((f) => f.id).join(", ")}`);
  }
  const expected = await references(tests, env);
  if (!expected.every(Array.isArray)) {
    throw Error("Upstream omitted an observation");
  }
  const directory = path.join(scratch, "xterm");
  fs.mkdirSync(directory, { recursive: true });
  fs.writeFileSync(
    path.join(directory, "observer.c"),
    "#include <ziran_value.h>\nvoid output(zx_value value){zxv_print(zxv_json_stringify(value));}\n"
  );
  fs.writeFileSync(
    path.join(directory, "ziran.toml"),
    '[entries]\nprobe_ts="probe.ts"\nprobe_lua="probe.lua"\nprobe_c="probe.c"\n'
  );
  const results: Record<string, any[]> = {};
  for (const lang of ["ts", "c", "lua"] as const) {
    const source = path.join(directory, "probe." + lang);
    fs.writeFileSync(source, program(lang, probes(lang, pinned.features), directory));
    const output = execFileSync("./ziran", ["run", source], {
      cwd: root,
      env,
      encoding: "utf8",
      timeout: 180000,
      maxBuffer: 16 * 1024 * 1024
    });
    results[lang] = output
      .trim()
      .split("\n")
      .map((line) => JSON.parse(line));
    if (results[lang].length !== expected.length) {
      throw Error(
        `Incomplete ${lang} observations: ${results[lang].length} / ${expected.length}`
      );
    }
  }
  let index = 0;
  return tests.flatMap((p) =>
    p.features.flatMap((ids) => {
      const i = index++,
        value = expected[i];
      const differences: string[] = [];
      const backends = Object.fromEntries(
        Object.entries(results).map(([key, actual]) => {
          const same = isDeepStrictEqual(value, actual[i]);
          if (!same) {
            differences.push(`${key} received ${JSON.stringify(actual[i])}`);
          }
          return [key, same ? "pass" : "fail"];
        })
      );
      const pass = Object.values(backends).every((v) => v === "pass");
      return ids.map((feature) => ({
        id: `xterm.${feature}.${i}`,
        feature,
        status: pass ? ("pass" as const) : ("fail" as const),
        detail: `@xterm/${p.browser ? "xterm" : "headless"} 6.0.0 ${p.name} ${JSON.stringify(value)} ${differences.join(", ")}`,
        backends
      }));
    })
  );
}
