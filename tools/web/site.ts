import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import type { ZxProgram } from "../../src/zx/format.ts";

const siteIndex = "application/vnd.ziran.site+json";

// A site is a set of public paths, not a flat collection of app artifacts.
// Keep URLs and response bodies intact, including script ordering, integrity
// attributes, CSS imports, metadata, and content visible before JS starts.
export function publishSite(program: ZxProgram, staging: string, output: string) {
  const resources = program.resources ?? [];
  const manifest = resources.at(-1);
  if (manifest?.mime !== siteIndex) {
    return false;
  }
  const routes = JSON.parse(
    new TextDecoder("utf-8", { fatal: true }).decode(manifest.bytes)
  );
  if (!Array.isArray(routes) || !routes.length) {
    throw Error("Missing website entry document");
  }
  const files = new Map<string, Uint8Array>();
  for (const pair of routes) {
    if (!Array.isArray(pair) || pair.length !== 2) {
      throw Error("Invalid website resource record");
    }
    const [route, index] = pair;
    if (
      typeof route !== "string" ||
      !Number.isInteger(index) ||
      index < 0 ||
      index >= resources.length - 1 ||
      files.has(route)
    ) {
      throw Error("Invalid website resource reference");
    }
    if (!files.size && resources[index].mime !== "text/html") {
      throw Error("Expected an HTML website entry");
    }
    files.set(route, resources[index].bytes);
  }
  const entry = `${path.basename(output)}.html`;
  const homepage = files.get(routes[0][0])!;
  if (files.has(entry) && files.get(entry) !== homepage) {
    throw Error(`Website output name collides with another page: ${entry}`);
  }
  // A renamed entry still needs its original URL for links back to it.
  files.set(entry, homepage);
  const directory = path.dirname(output);
  fs.mkdirSync(directory, { recursive: true });
  const cache = path.join(path.dirname(path.dirname(staging)), "web-artifacts");
  const key = createHash("sha256").update(path.resolve(output)).digest("hex");
  const record = path.join(cache, `${key}.site.json`);
  const previous = new Map<string, string>(
    fs.existsSync(record) ? JSON.parse(fs.readFileSync(record, "utf8")) : []
  );
  const next = new Map<string, string>();
  const digest = (bytes: Uint8Array) =>
    createHash("sha256").update(bytes).digest("hex");
  const publish = new Set<string>();
  const remove = new Set<string>();
  // Validate the entire plan before touching output. Resources can come from
  // a previously built image with no source tree. Never follow directory or
  // leaf symlinks, or replace unrelated files in a shared output folder.
  for (const route of new Set([...files.keys(), ...previous.keys()])) {
    const parts = route.split("/");
    let target = directory;
    for (const [i, part] of parts.entries()) {
      if (!part || part === "." || part === ".." || /[\\:\0]/.test(part)) {
        throw Error(`Invalid website path: ${route}`);
      }
      const leaf = i === parts.length - 1;
      target = path.join(target, part);
      const stat = fs.lstatSync(target, { throwIfNoEntry: false });
      if (
        (!leaf && files.has(parts.slice(0, i + 1).join("/"))) ||
        (stat && (leaf ? !stat.isFile() : !stat.isDirectory()))
      ) {
        throw Error(`Conflicting website path: ${route}`);
      }
    }
    const bytes = files.get(route);
    const current = fs.existsSync(target) ? digest(fs.readFileSync(target)) : undefined;
    if (bytes) {
      const hash = digest(bytes);
      if (current && current !== hash && current !== previous.get(route)) {
        throw Error(`Website output would overwrite an unrelated file: ${route}`);
      }
      if (current !== hash) {
        publish.add(route);
      }
      if (current === previous.get(route) || current !== hash) {
        next.set(route, hash);
      }
    } else if (current && current === previous.get(route)) {
      remove.add(target);
    }
  }
  for (const route of publish) {
    const target = path.join(directory, route);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.writeFileSync(target, files.get(route)!);
  }
  for (const target of remove) {
    fs.unlinkSync(target);
  }
  fs.mkdirSync(cache, { recursive: true });
  fs.writeFileSync(record, JSON.stringify([...next]));
  return true;
}
