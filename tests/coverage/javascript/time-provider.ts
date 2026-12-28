import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { zoneFiles } from "../../../tools/web/zoneinfo.ts";

// Native and ZX read the system files at execution time. The Web engine
// embeds them at build time, so reject drift between those two steps.
export function zoneFingerprint(directory = "/usr/share/zoneinfo") {
  const hash = createHash("sha256");
  for (const file of zoneFiles(directory)) {
    const digest = createHash("sha256").update(fs.readFileSync(file.source)).digest();
    hash.update(file.path).update("\0").update(digest);
  }
  return hash.digest("hex");
}

// The ZX runner gets named time zones through zx-modules.so. The standalone
// native runtime needs the corresponding sources and registration explicitly.
export function timeProvider(
  root: string,
  run: (file: string, args: string[]) => string
) {
  const manifest = "modules/time/native.json";
  const { register, web } = JSON.parse(
    fs.readFileSync(path.join(root, manifest), "utf8")
  );
  const files = (target: "native" | "web") =>
    run("python3", ["tools/runner/sources.py", target, manifest]).trim().split(/\r?\n/);
  const sources = files("native");
  const webSources = files("web");
  if (
    !Array.isArray(web.engine) ||
    !web.engine.includes("time.zoneFile") ||
    typeof register !== "string" ||
    !/^[A-Za-z_]\w*$/.test(register) ||
    [...sources, ...webSources].some(
      (file) => !/^modules\/time\/(?:\w[\w-]*\/)*[\w-]+\.c$/.test(file)
    )
  ) {
    throw Error("Invalid native time provider");
  }
  return {
    register,
    sources,
    web: {
      seed: 'import { native } from "ziran";\nnative("time.zoneFile")("Etc/UTC");\n',
      sources: webSources.map((file) => path.join(root, file)),
      engine: web.engine as string[],
      initializers: [register],
      features: (web.features ?? []) as string[]
    }
  };
}
