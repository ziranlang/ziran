import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { createHash } from "node:crypto";

type Feature = {
  id: string;
  category: string;
  name: string;
  url: string;
  syntax?: string;
  reason?: string;
};

const here = path.dirname(fileURLToPath(import.meta.url));
const version = "5.1.5";
const manualUrl = "https://www.lua.org/manual/5.1/manual.html";
const interpreterUrl = `https://www.lua.org/ftp/lua-${version}.tar.gz`;
const testsUrl = "https://www.lua.org/tests/lua5.1-tests.tar.gz";
const license = "MIT (https://www.lua.org/license.html)";

async function fetchBytes(url: string) {
  const response = await fetch(url);
  if (!response.ok) {
    throw Error(`${url}: HTTP ${response.status}`);
  }
  return Buffer.from(await response.arrayBuffer());
}

const sha256 = (bytes: Uint8Array) => createHash("sha256").update(bytes).digest("hex");

function plainText(html: string) {
  return html
    .replace(/<[^>]+>/g, "")
    .replace(/&acute;|`/g, "")
    .replace(/&lt;/g, "<")
    .replace(/&gt;/g, ">")
    .replace(/&ndash;/g, "-")
    .replace(/&nbsp;/g, " ")
    .replace(/&amp;/g, "&")
    .replace(/\s+/g, " ")
    .trim();
}

function sections(manual: string) {
  return [
    ...manual.matchAll(/<h[1-4]>([0-9.]+) &ndash; <a name="([0-9.]+)">([^<]+)<\/a>/g)
  ].map((match) => ({
    offset: match.index,
    number: match[2],
    title: plainText(match[3])
  }));
}

function sectionAt(list: ReturnType<typeof sections>, offset: number) {
  let current = list[0];
  for (const section of list) {
    if (section.offset > offset) {
      break;
    }
    current = section;
  }
  return current;
}

function language(list: ReturnType<typeof sections>): Feature[] {
  return list
    .filter((section) => section.number.startsWith("2."))
    .map((section) => ({
      id: `language/${section.number} ${section.title}`,
      category: "language",
      name: section.title,
      url: `${manualUrl}#${section.number}`
    }));
}

function grammar(manual: string): Feature[] {
  const block = manual.slice(manual.indexOf('<a name="8">'));
  const pre = block.slice(block.indexOf("<pre>") + 5, block.indexOf("</pre>"));
  const features: Feature[] = [];
  for (const production of pre.split(/\n\s*\n/)) {
    const text = plainText(production);
    const separator = text.indexOf("::=");
    if (separator < 0) {
      continue;
    }
    const name = text.slice(0, separator).trim();
    const body = text.slice(separator + 3).trim();
    const alternatives =
      name === "chunk" || name === "block" ? [body] : body.split(" | ");
    for (const alternative of alternatives) {
      const syntax = alternative.trim();
      features.push({
        id: `syntax/${name}/${syntax}`,
        category: "syntax",
        name: `${name} ::= ${syntax}`,
        url: `${manualUrl}#8`
      });
    }
  }
  return features;
}

function metamethods(manual: string, list: ReturnType<typeof sections>): Feature[] {
  const start = manual.indexOf('<a name="2.8">');
  const end = manual.indexOf('<a name="2.9">');
  const names = new Map<string, string>();
  for (const match of manual.slice(start, end).matchAll(/<li><b>"([a-z]+)":<\/b>/g)) {
    names.set("__" + match[1], "2.8");
  }
  for (const match of manual.matchAll(/(?:<code>|")(__[a-z]+)(?:<\/code>|")/g)) {
    if (!names.has(match[1])) {
      names.set(match[1], sectionAt(list, match.index).number);
    }
  }
  return [...names].map(([name, section]) => ({
    id: `metamethods/${name}`,
    category: "metamethods",
    name,
    url: `${manualUrl}#${section}`
  }));
}

function library(manual: string, list: ReturnType<typeof sections>) {
  const features: Feature[] = [];
  const excluded: Feature[] = [];
  for (const match of manual.matchAll(
    /<a name="pdf-([^"]+)"><code>([^<]*)<\/code><\/a>/g
  )) {
    const name = match[1];
    const section = sectionAt(list, match.index).number;
    const feature: Feature = {
      id: `library/${name}`,
      category: "library",
      name,
      url: `${manualUrl}#pdf-${name}`,
      ...(plainText(match[2]) !== name ? { syntax: plainText(match[2]) } : {})
    };
    if (section.startsWith("5") && !/^(luaopen_|lualib\.h$)/.test(name)) {
      features.push(feature);
    } else {
      const reason = section.startsWith("6")
        ? "Standalone lua program option, not the language or its standard library"
        : "C application programming interface, not the language or its standard library";
      excluded.push({ ...feature, category: "c-api", reason });
    }
  }
  return { features, excluded };
}

const manualBytes = await fetchBytes(manualUrl);
const manual = manualBytes.toString("latin1");
if (!manual.includes("<title>Lua 5.1 Reference Manual</title>")) {
  throw Error("Unexpected manual document");
}
const list = sections(manual);
const libraries = library(manual, list);
const features = [
  ...language(list),
  ...grammar(manual),
  ...metamethods(manual, list),
  ...libraries.features
];
if (new Set(features.map((feature) => feature.id)).size !== features.length) {
  throw Error("Duplicate Lua inventory feature");
}
const jit = JSON.parse(
  execFileSync("python3", [path.join(here, "luajit.py")], { encoding: "utf8" })
);
const known = new Set(features.map((f) => f.id));
for (const name of jit.names) {
  const id = `library/${name}`;
  if (!known.has(id)) {
    features.push({ id, name, category: "LuaJIT", url: jit.source.url });
  }
}
const inventory = {
  $schema: "../inventory.schema.json",
  suite: "lua",
  sources: [
    {
      name: "Lua 5.1 Reference Manual",
      version: "5.1",
      url: manualUrl,
      sha256: sha256(manualBytes),
      license
    },
    {
      name: "Official Lua interpreter (oracle)",
      version,
      url: interpreterUrl,
      sha256: sha256(await fetchBytes(interpreterUrl)),
      license
    },
    {
      name: "Official Lua 5.1 test suite (behavior case reference)",
      version: "5.1",
      url: testsUrl,
      sha256: sha256(await fetchBytes(testsUrl)),
      license
    },
    jit.source
  ],
  features,
  excluded: libraries.excluded
};
fs.writeFileSync(
  path.join(here, "inventory.json"),
  JSON.stringify(inventory, null, 2) + "\n"
);
console.log(`lua: ${features.length} features, ${libraries.excluded.length} excluded`);
