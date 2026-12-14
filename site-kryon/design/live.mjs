// Give each live app a first paint before its engine and document arrive.
// The web renderer replaces the body contents on its first mounted view.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";

const template = readFileSync(new URL("./live.html.in", import.meta.url), "utf8");
for (const name of ["Explorer", "Kanban", "Workbook"]) {
  const dir = new URL(`../live/${name.toLowerCase()}/`, import.meta.url);
  const digest = (file, encoding) =>
    createHash("sha256")
      .update(readFileSync(new URL(file, dir)))
      .digest(encoding);
  // The CDN caches JavaScript longer than the ZX file whose integrity it checks.
  const version = digest("index.js", "hex").slice(0, 16);
  const html = template
    .replaceAll("{{app}}", name)
    .replaceAll("{{version}}", version)
    .replaceAll("{{integrity}}", "sha256-" + digest("index-web.zx", "base64"));
  writeFileSync(new URL("index.html", dir), html);
}
