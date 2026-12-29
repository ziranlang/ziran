import { base, baseSource, constants } from "./base.ts";
import { observe } from "./observe.ts";
import { createHash } from "node:crypto";
import { shaderSources } from "./shaderSources.ts";
import { webgl } from "./webgl.ts";
import { prepare } from "./freeze.ts";
import { providers } from "./providers.ts";
import { providerReference } from "./oracle.ts";
import { audio } from "./audio.ts";
import { nodes } from "./nodes.ts";
import { solids } from "./solids.ts";
import { asyncLoads } from "./asyncLoads.ts";
import { loaders } from "./loaders.ts";
import { motion } from "./motion.ts";
import { views } from "./views.ts";
import { spatial } from "./spatial.ts";
import { textures } from "./textures.ts";
import { materials } from "./materials.ts";
import { curves } from "./curves.ts";
import { maths } from "./maths.ts";
import { sceneItems } from "./sceneItems.ts";
import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import * as THREE from "three";
import { buffers } from "./buffers.ts";
import { inventory } from "./inventory.ts";

const root = path.resolve(import.meta.dirname, "../../..");

// Reference and Ziran run the same operations, including all mutations.
// Read the typed probe bodies verbatim so Node's transpiler cannot rewrite
// the public imports or introduce any reference results into a probe.
const operations = [
  buffers,
  sceneItems,
  shaderSources,
  maths,
  curves,
  materials,
  textures,
  spatial,
  views,
  motion,
  loaders,
  solids,
  nodes,
  audio,
  providers,
  asyncLoads
];

function sharedSource(operation: (typeof operations)[number]) {
  const text = fs.readFileSync(
    new URL(`./${operation.name}.ts`, import.meta.url),
    "utf8"
  );
  const start = text.indexOf(
    `export ${operation === asyncLoads || operation === providers ? "async " : ""}function ${operation.name}(`
  );
  if (start < 0) {
    throw Error(`Cannot find ${operation.name} probe`);
  }
  return text.slice(start);
}

const probe = `import {print} from "ziran";
import * as THREE from "./build/three.zx";
${operations.map(sharedSource).join("\n")}
export async function main() {
 ${operations.map((operation) => `print(JSON.stringify(${operation === asyncLoads || operation === providers ? "await " : ""}${operation.name}()));`).join("\n ")}
${baseSource}
}`;

export async function three(
  reference: unknown,
  scratch: string,
  env: NodeJS.ProcessEnv
) {
  if (!isDeepStrictEqual(reference, inventory())) {
    throw Error("Three.js inventory does not match the installed pinned reference");
  }
  const directory = path.join(scratch, "three");
  fs.mkdirSync(directory);
  const source = path.join(directory, "probe.ts");
  fs.writeFileSync(
    path.join(directory, "ziran.toml"),
    '[entries]\nprobe = "probe.ts"\nc = "bridge.c"\nlua = "bridge.lua"\njs = "bridge.mjs"\n'
  );
  fs.writeFileSync(source, probe);
  const run = (command: string, args: string[], timeout = 180000) =>
    execFileSync(command, args, {
      cwd: root,
      env: { ...env, ZIRAN_ROOT: root },
      encoding: "utf8",
      timeout
    });
  const execute = prepare(root, directory, run);
  // The clients all import the same compiled image and declarations. This
  // catches lost constructor signatures and language-specific ABI errors.
  run("./ziran", [
    "build",
    "modules/three/three.ts",
    "--target",
    "zx",
    "-o",
    path.join(directory, "build", "three.zx")
  ]);
  const vertices = new THREE.Float32BufferAttribute([0, 0, 0, 1, 1, 0, -1, 1, 0], 3);
  vertices.setXYZ(1, 4, 2, 0);
  const geometry = new THREE.BufferGeometry();
  geometry.setAttribute("position", vertices);
  geometry.setIndex([0, 1, 2]);
  geometry.scale(2, 2, 1);
  const graphics = await providerReference();
  const renderer = graphics.WebGLRenderer as unknown[];
  const bridgeExpected = [
    geometry.getAttribute("position").getX(1),
    geometry.getIndex()!.getX(2),
    renderer[3],
    renderer[4]
  ];
  for (const language of ["c", "lua", "mjs"]) {
    const client = path.join(directory, `bridge.${language}`);
    fs.copyFileSync(new URL(`./bridge.${language}`, import.meta.url), client);
    const actual = JSON.parse(run("./ziran", ["run", client]));
    if (!isDeepStrictEqual(actual, bridgeExpected)) {
      throw Error(
        `Three ${language} bridge returned ${JSON.stringify(actual)}, expected ${JSON.stringify(bridgeExpected)}`
      );
    }
  }
  const expected = base();
  for (const operation of operations) {
    for (const [key, value] of Object.entries(
      operation === providers ? graphics : await operation()
    )) {
      if (Object.hasOwn(expected, key) || value === undefined) {
        throw Error(`Invalid Three.js reference: ${key}`);
      }
      expected[key] = value;
    }
  }
  const results: Record<string, Record<string, unknown>> = {};
  const graphicsOnly = await webgl(path.join(directory, "build", "three.zx"));
  const { zx, native, measurement } = execute(source, expected);
  if (graphicsOnly.measurement.module_sha256 !== measurement.artifacts.module) {
    throw Error("WebGL2 used a different Three module");
  }
  results.zx = observe(zx);
  results.native = observe(native);
  const cases = Object.entries(expected).map(([feature, value]) => {
    const backends: Record<string, "pass" | "fail"> = {};
    const mismatches: string[] = [];
    for (const [key, actual] of Object.entries(results)) {
      if (isDeepStrictEqual(value, actual[feature])) {
        backends[key] = "pass";
      } else {
        backends[key] = "fail";
        mismatches.push(`${key} received ${JSON.stringify(actual[feature])}`);
      }
    }
    const pass = mismatches.length === 0;
    // Keep the report compact after comparing the full GLSL source above.
    const detail =
      feature.startsWith("ShaderChunk.") && typeof value === "string"
        ? `GLSL source, ${value.length} characters, SHA-256 ${createHash("sha256").update(value).digest("hex")}`
        : JSON.stringify(value);
    const kind = constants.some(([name]) => name === feature) ? "value" : "operation";
    return {
      id: `three.${feature}.${kind}`,
      feature,
      status: pass ? ("pass" as const) : ("fail" as const),
      backends,
      detail: [`Three.js r180 observation ${detail}`, ...mismatches].join(", ")
    };
  });
  for (const row of graphicsOnly.cases) {
    if (Object.hasOwn(expected, row.feature)) {
      throw Error(`Duplicate portable and WebGL2 observation for ${row.feature}`);
    }
  }
  return Object.assign([...cases, ...graphicsOnly.cases], {
    measurement: { ...measurement, webgl2: graphicsOnly.measurement }
  });
}
