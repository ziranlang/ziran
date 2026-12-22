/* What each language can reach in LÖVE. The typed interface love.ts is what
 * TypeScript, JavaScript, Python, C and Java import; Lua uses the `love`
 * table, which cases.lua measures. */
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import ts from "typescript";
import { buildCompiler } from "../compiler.ts";
import { browser } from "./browser.ts";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../../..");
const games: Record<string, string> = {
  Lua: "game.lua",
  TypeScript: "game.ts",
  JavaScript: "game.js",
  Python: "game.py",
  C: "game.c",
  Java: "Game.java",
  "Lists and records": "values.ts"
};
/* One of each kind of frontend also plays in a browser, where no other part of the
 * program asks for the waiting that LÖVE's files, dialogs and sleep need. */
const browsed = ["Lua", "TypeScript", "C"];
/* Declared differently on purpose, with the reason. */
const known: Record<string, string> = {
  "Data:clone": "the TypeScript checker rejects a narrower clone in ImageData",
  "Data:getFFIPointer": "a LuaJIT FFI pointer"
};

interface Feature {
  id: string;
  category: string;
}

/** The inventory's functions, methods and callbacks that love.ts lacks. */
export function missing(file = path.join(root, "modules/love/love.ts")) {
  const { features } = JSON.parse(
    fs.readFileSync(path.join(here, "inventory.json"), "utf8")
  ) as { features: Feature[] };
  const program = ts.createProgram([file], {
    noEmit: true,
    skipLibCheck: true,
    allowImportingTsExtensions: true,
    target: ts.ScriptTarget.ESNext,
    module: ts.ModuleKind.ESNext,
    moduleResolution: ts.ModuleResolutionKind.Bundler
  });
  const checker = program.getTypeChecker();
  const source = program.getSourceFile(file);
  const module = source && checker.getSymbolAtLocation(source);
  if (!module) {
    throw Error(`Cannot read the exports of ${file}`);
  }
  const exports = new Map(
    checker.getExportsOfModule(module).map((symbol) => [symbol.name, symbol])
  );
  const members = (name: string, kind: "value" | "type") => {
    const symbol = exports.get(name);
    if (!symbol) {
      return new Set<string>();
    }
    const type =
      kind === "type"
        ? checker.getDeclaredTypeOfSymbol(symbol)
        : checker.getTypeOfSymbol(symbol);
    return new Set(checker.getPropertiesOfType(type).map((member) => member.name));
  };
  const callbacks = members("Love", "type");
  const checked = features.filter(({ category }) =>
    / (functions|methods)$|^callbacks$/.test(category)
  );
  const absent = checked.filter(({ id, category }) => {
    if (id in known) {
      return false;
    }
    if (category === "callbacks") {
      return !callbacks.has(id.slice("love.".length));
    }
    const [owner, method] = id.split(":");
    if (method) {
      const type = owner === "Object" ? "LoveObject" : owner;
      return !members(type, "type").has(method);
    }
    const names = id.split(".").slice(1);
    return names.length === 1
      ? !exports.has(names[0])
      : !members(names[0], "value").has(names[1]);
  });
  return { checked: checked.length, absent: absent.map(({ id }) => id) };
}

function run(command: string, args: string[], env: NodeJS.ProcessEnv, timeout: number) {
  return new Promise<string>((resolve, reject) => {
    const child = spawn(command, args, { cwd: root, env, timeout });
    let output = "";
    let errors = "";
    child.stdout.on("data", (data) => (output += data));
    child.stderr.on("data", (data) => (errors += data));
    child.on("error", reject);
    child.on("close", (status, signal) =>
      status === 0
        ? resolve(output)
        : reject(
            Error(`${path.basename(command)} ended with ${status ?? signal}: ${errors}`)
          )
    );
  });
}

/** Runs one small game per language, which must all print expected.txt, and
 * values.ts, which must print values.txt. */
export async function play() {
  const directory = path.join(here, "languages");
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-love-languages-"));
  const env: NodeJS.ProcessEnv = {
    ...process.env,
    ZIRAN_ROOT: root,
    HARMONY_DESKTOP_RECOVERY: "0"
  };
  delete env.WAYLAND_DISPLAY;
  const results: Record<string, string> = {};
  const waiting = Object.entries(games);
  const work = async () => {
    for (let next = waiting.shift(); next; next = waiting.shift()) {
      const [language, game] = next;
      const name = game === "values.ts" ? "values.txt" : "expected.txt";
      const expected = fs.readFileSync(path.join(directory, name), "utf8");
      try {
        const binary = path.join(scratch, language);
        await run(
          path.join(root, "build/ziran-compile"),
          ["build", path.join(directory, game), "--target", "native", "-o", binary],
          env,
          300000
        );
        const output = await run(
          path.join(root, "tools/private-display"),
          [binary],
          { ...env, XDG_DATA_HOME: path.join(scratch, `${language}-saves`) },
          30000
        );
        // Lua's print separates values with tabs.
        const text = output.replaceAll("\t", " ");
        results[language] = text === expected ? "pass" : `fail: printed ${text}`;
      } catch (error) {
        results[language] = `fail: ${(error as Error).message}`;
      }
    }
  };
  try {
    await Promise.all([work(), work(), work()]);
    const expected = fs.readFileSync(path.join(directory, "expected.txt"), "utf8");
    for (const language of browsed) {
      const page = path.join(scratch, `${language}-page`);
      try {
        await run(
          path.join(root, "build/ziran-compile"),
          [
            "build",
            path.join(directory, games[language]),
            "--target",
            "web",
            "-o",
            page
          ],
          env,
          480000
        );
        const output = await browser(
          page,
          scratch,
          env,
          expected.trim().split("\n").at(-1)
        );
        const text = output.replaceAll("\t", " ");
        results[`${language} in a browser`] =
          text === expected ? "pass" : `fail: printed ${text}`;
      } catch (error) {
        results[`${language} in a browser`] = `fail: ${(error as Error).message}`;
      }
    }
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
  return results;
}

/** Prints both results. False when an API is missing or a game fails. */
export async function languages() {
  const { checked, absent } = missing();
  const declared = checked - absent.length - Object.keys(known).length;
  const played = await play();
  for (const [language, game] of Object.entries(games)) {
    const api =
      language === "Lua"
        ? "love table, "
        : game === "values.ts"
          ? ""
          : `${declared}/${checked} declared, `;
    console.log(`${language}: ${api}${played[language]}`);
  }
  for (const language of browsed) {
    console.log(`${language} in a browser: ${played[`${language} in a browser`]}`);
  }
  for (const id of absent) {
    console.log(`missing outside Lua: ${id}`);
  }
  for (const [id, reason] of Object.entries(known)) {
    console.log(`not declared: ${id} (${reason})`);
  }
  return !absent.length && Object.values(played).every((result) => result === "pass");
}

if (
  process.argv[1] &&
  pathToFileURL(path.resolve(process.argv[1])).href === import.meta.url
) {
  buildCompiler();
  if (!(await languages())) {
    process.exitCode = 1;
  }
}
