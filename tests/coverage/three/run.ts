import { createHash } from "node:crypto";
import { shaderSources } from "./shaderSources.ts";
import { prepare } from "./freeze.ts";
import { providers } from "./providers.ts";
import { providerReference } from "./oracle.ts";
import { audio } from "./audio.ts";
import { nodes } from "./nodes.ts";
import { solids } from "./solids.ts";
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
  providers
];

function sharedSource(operation: () => Record<string, unknown>) {
  const text = fs.readFileSync(
    new URL(`./${operation.name}.ts`, import.meta.url),
    "utf8"
  );
  const start = text.indexOf(`export function ${operation.name}(`);
  if (start < 0) {
    throw Error(`Cannot find ${operation.name} probe`);
  }
  return text.slice(start);
}

// Only names enter the Ziran probe. All values come from the public C-backed
// entry at execution time. Aliases and empty strings must survive the bridge.
const enumerationNames = new Set([
  "MOUSE",
  "TOUCH",
  "TimestampQuery",
  "InterpolationSamplingMode",
  "InterpolationSamplingType"
]);
const constants = Object.entries(THREE).filter(
  ([key, value]) =>
    typeof value === "string" || typeof value === "number" || enumerationNames.has(key)
);

// Compare observer values, not private object layouts. The portable descriptors
// become ordinary Fiber nodes, so geometry and light inputs live on props.
function expectedValues(): Record<string, unknown> {
  const scene = new THREE.Scene();
  const group = new THREE.Group();
  const box = new THREE.BoxGeometry(4, 5, 6);
  const ink = new THREE.MeshStandardMaterial({
    color: "#3480ff",
    roughness: 0.36,
    metalness: 0.2
  });
  const mesh = new THREE.Mesh(box, ink);
  group.position.set(-3, 1, 8);
  group.rotation.set(0.25, -1, 0.5);
  group.scale.setScalar(3);
  group.add(mesh);
  scene.add(group);
  const a = new THREE.Vector2(4, -2),
    b = new THREE.Vector3().set(9, -3, 2);
  const shape = new THREE.Shape();
  shape.moveTo(0, 0);
  shape.lineTo(4, 0);
  shape.lineTo(4, 4);
  shape.lineTo(2, 2);
  shape.lineTo(0, 4);
  shape.closePath();
  const flat = new THREE.ShapeGeometry(shape);
  const raised = new THREE.ExtrudeGeometry(shape, { depth: 3, bevelEnabled: false });
  raised.computeBoundingBox();
  const p = new THREE.PlaneGeometry(3, 5).parameters;
  const s = new THREE.SphereGeometry(5, 12, 9).parameters;
  const c = new THREE.CircleGeometry(2, 20).parameters;
  const basic = new THREE.MeshBasicMaterial({ opacity: 0.4, transparent: true });
  const diffuse = new THREE.MeshLambertMaterial({ color: "#dd5500" });
  const ambient = new THREE.AmbientLight("#ffffff", 0.73);
  const sun = new THREE.DirectionalLight("#fffaff", 2.5);
  const sky = new THREE.HemisphereLight("#112233", "#445566", 1.75);
  return {
    ...Object.fromEntries(constants),
    Vector2: [a.x, a.y],
    Vector3: [b.x, b.y, b.z],
    Scene: [scene.type, scene.children.length, scene.children[0].type],
    Group: [
      group.position.x,
      group.position.z,
      group.rotation.y,
      group.scale.y,
      group.children[0].type
    ],
    Mesh: [mesh.type, mesh.geometry === box, mesh.material === ink, mesh.visible],
    BoxGeometry: [box.parameters.width, box.parameters.height, box.parameters.depth],
    PlaneGeometry: [p.width, p.height],
    SphereGeometry: [s.radius, s.widthSegments, s.heightSegments],
    CircleGeometry: [c.radius, c.segments],
    MeshBasicMaterial: [basic.opacity, basic.transparent],
    MeshLambertMaterial: "#" + diffuse.color.getHexString(),
    MeshStandardMaterial: [
      "#" + ink.color.getHexString(),
      ink.roughness,
      ink.metalness
    ],
    Shape: shape.getPoints().flatMap((point: any) => [point.x, point.y]),
    ShapeGeometry: [flat.attributes.position.count, flat.index!.count],
    ExtrudeGeometry: [
      raised.boundingBox!.min.z,
      raised.boundingBox!.max.z,
      raised.attributes.position.count / 3
    ],
    AmbientLight: ambient.intensity,
    DirectionalLight: [sun.intensity, sun.position.y],
    HemisphereLight: ["#" + sky.groundColor.getHexString(), sky.intensity]
  };
}

const probe = `import {print} from "ziran";
import * as THREE from "./build/three.zx";
${operations.map(sharedSource).join("\n")}
export function main() {
 ${operations.map((operation) => `print(JSON.stringify(${operation.name}()));`).join("\n ")}
 const scene:any=new THREE.Scene();
 const group:any=new THREE.Group();
 const box:any=new THREE.BoxGeometry(4,5,6);
 const ink:any=new THREE.MeshStandardMaterial({color:'#3480ff',roughness:.36,metalness:.2});
 const mesh:any=new THREE.Mesh(box,ink);
 group.position.set(-3,1,8);group.rotation.set(.25,-1,.5);group.scale.setScalar(3);group.add(mesh);scene.add(group);
 const a=new THREE.Vector2(4,-2),b=new THREE.Vector3().set(9,-3,2);
 const shape:any=new THREE.Shape();shape.moveTo(0,0);shape.lineTo(4,0);shape.lineTo(4,4);shape.lineTo(2,2);shape.lineTo(0,4);shape.closePath();
 const flat:any=new THREE.ShapeGeometry(shape);
 const raised:any=new THREE.ExtrudeGeometry(shape,{depth:3,bevelEnabled:false});
 const vertices=raised.children[0].props.array;
 let min=Infinity,max=-Infinity;
 for(let i=2;i<vertices.length;i+=3) { min=Math.min(min,vertices[i]); max=Math.max(max,vertices[i]); }
 const plane:any=new THREE.PlaneGeometry(3,5);
 const sphere:any=new THREE.SphereGeometry(5,12,9);
 const circle:any=new THREE.CircleGeometry(2,20);
 const basic:any=new THREE.MeshBasicMaterial({opacity:.4,transparent:true});
 const diffuse:any=new THREE.MeshLambertMaterial({color:'#dd5500'});
 const ambient:any=new THREE.AmbientLight('#ffffff',.73);
 const sun:any=new THREE.DirectionalLight('#fffaff',2.5);
 const sky:any=new THREE.HemisphereLight('#112233','#445566',1.75);
 const observations:any={};
 ${constants.map(([name]) => `observations.${name} = THREE.${name};`).join("\n ")}
 print(JSON.stringify(observations));
 print(JSON.stringify({
  Vector2:[a.x,a.y],Vector3:[b.x,b.y,b.z],
  Scene:[scene.type,scene.children.length,scene.children[0].type],
  Group:[group.position.x,group.position.z,group.rotation.y,group.scale.y,group.children[0].type],
  Mesh:[mesh.type,mesh.geometry===box,mesh.material===ink,mesh.visible],
  BoxGeometry:box.props.args,PlaneGeometry:plane.props.args,SphereGeometry:sphere.props.args,CircleGeometry:circle.props.args,
  MeshBasicMaterial:[basic.props.opacity,basic.props.transparent],MeshLambertMaterial:diffuse.props.color,
  MeshStandardMaterial:[ink.props.color,ink.props.roughness,ink.props.metalness],
  Shape:shape.getPoints().flatMap((point:any)=>[point.x,point.y]),ShapeGeometry:[flat.children[0].props.array.length/3,flat.children[3].props.array.length],
  ExtrudeGeometry:[min,max,raised.children[3].props.array.length/3],
  AmbientLight:ambient.props.intensity,DirectionalLight:[sun.props.intensity,sun.position.y],HemisphereLight:[sky.props.groundColor,sky.props.intensity]
 }));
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
  const expected = expectedValues();
  for (const operation of operations) {
    for (const [key, value] of Object.entries(
      operation === providers ? graphics : operation()
    )) {
      if (Object.hasOwn(expected, key) || value === undefined) {
        throw Error(`Invalid Three.js reference: ${key}`);
      }
      expected[key] = value;
    }
  }
  const results: Record<string, Record<string, unknown>> = {};
  function observe(output: string) {
    const values: Record<string, unknown> = {};
    for (const line of output.trim().split("\n")) {
      for (const [name, value] of Object.entries(JSON.parse(line))) {
        if (Object.hasOwn(values, name)) {
          throw Error(`Duplicate Three.js observation: ${name}`);
        }
        values[name] = value;
      }
    }
    return values;
  }
  const { zx, native, measurement } = execute(source, expected);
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
  return Object.assign(cases, { measurement });
}
