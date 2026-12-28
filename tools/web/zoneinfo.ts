import fs from "node:fs";
import path from "node:path";

// Package the zones declared in one IANA database. Some installations omit
// symlinks, so use the Link records to select each alias's TZif source.
export function zoneFiles(directory = process.env.TZDIR ?? "/usr/share/zoneinfo") {
  const root = fs.realpathSync(directory);
  function source(name: string) {
    const file = fs.realpathSync(path.join(root, name));
    if (!file.startsWith(root + path.sep) || !fs.statSync(file).isFile()) {
      throw Error(`Zoneinfo file outside its database: ${name}`);
    }
    return file;
  }
  const zones = new Map<string, string>();
  const index = fs.readFileSync(source("tzdata.zi"), "utf8");
  for (const line of index.split("\n")) {
    const [record, target, alias] = line.trim().split(/\s+/, 3);
    const link = record === "L" || record === "Link";
    if (!link && record !== "Z" && record !== "Zone") {
      continue;
    }
    const name = link ? alias : target;
    if (
      !name ||
      !/^[A-Za-z0-9_+-][A-Za-z0-9_+.-]*(?:\/[A-Za-z0-9_+-][A-Za-z0-9_+.-]*)*$/.test(
        name
      ) ||
      name.includes("..") ||
      zones.has(name) ||
      (link && name === target)
    ) {
      throw Error(`Invalid zoneinfo name ${name}`);
    }
    zones.set(name, target);
  }
  if (
    !zones.size ||
    Array.from(zones.values()).some((target) => zones.get(target) !== target)
  ) {
    throw Error("Incomplete IANA time zone database");
  }
  return Array.from(zones.keys())
    .sort()
    .map((name) => {
      const file = source(zones.get(name)!);
      const data = fs.readFileSync(file);
      if (
        data.length < 44 ||
        data.length >= 65536 ||
        data.toString("latin1", 0, 4) !== "TZif"
      ) {
        throw Error(`Invalid TZif file for ${name}`);
      }
      return { source: file, path: `/ziran/time/zoneinfo/${name}` };
    });
}
