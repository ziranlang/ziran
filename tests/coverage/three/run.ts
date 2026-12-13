import fs from "node:fs";
import path from "node:path";
import { execFileSync } from "node:child_process";
import { isDeepStrictEqual } from "node:util";
import * as THREE from "three";
import { inventory } from "./inventory.ts";

const root = path.resolve(import.meta.dirname, "../../..");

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
import * as THREE from ${JSON.stringify(path.join(root, "modules/three/three"))};
export function main() {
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
 print(JSON.stringify({
  Vector2:[a.x,a.y],Vector3:[b.x,b.y,b.z],
  Scene:[scene.type,scene.children.length,scene.children[0].type],
  Group:[group.position.x,group.position.z,group.rotation.y,group.scale.y,group.children[0].type],
  Mesh:[mesh.type,mesh.geometry===box,mesh.material===ink,mesh.visible],
  BoxGeometry:box.props.args,PlaneGeometry:plane.props.args,SphereGeometry:sphere.props.args,CircleGeometry:circle.props.args,
  MeshBasicMaterial:[basic.props.opacity,basic.props.transparent],MeshLambertMaterial:diffuse.props.color,
  MeshStandardMaterial:[ink.props.color,ink.props.roughness,ink.props.metalness],
  Shape:shape.path.flat(),ShapeGeometry:[flat.children[0].props.array.length/3,flat.children[3].props.array.length],
  ExtrudeGeometry:[min,max,raised.children[3].props.array.length/3],
  AmbientLight:ambient.props.intensity,DirectionalLight:[sun.props.intensity,sun.position.y],HemisphereLight:[sky.props.groundColor,sky.props.intensity]
 }));
}`;

export function three(reference: unknown, scratch: string, env: NodeJS.ProcessEnv) {
  if (!isDeepStrictEqual(reference, inventory())) {
    throw Error("Three.js inventory does not match the installed pinned reference");
  }
  const directory = path.join(scratch, "three");
  fs.mkdirSync(directory);
  const source = path.join(directory, "probe.ts");
  const binary = path.join(directory, "build", "probe");
  fs.writeFileSync(
    path.join(directory, "ziran.toml"),
    '[entries]\nprobe = "probe.ts"\n'
  );
  fs.writeFileSync(source, probe);
  const run = (command: string, args: string[]) =>
    execFileSync(command, args, { cwd: root, env, encoding: "utf8", timeout: 180000 });
  const expected = expectedValues();
  const results: Record<string, Record<string, unknown>> = {};
  results.zx = JSON.parse(run("./ziran", ["run", source]));
  run("./ziran", ["build", source, "--target", "native", "-o", binary]);
  results.native = JSON.parse(run(binary, []));
  return Object.entries(expected).map(([feature, value]) => {
    const backends = Object.fromEntries(
      Object.entries(results).map(([key, actual]) => [
        key,
        isDeepStrictEqual(value, actual[feature])
          ? "pass"
          : `expected ${JSON.stringify(value)}, received ${JSON.stringify(actual[feature])}`
      ])
    );
    const pass = Object.values(backends).every((value) => value === "pass");
    return {
      id: `three.${feature}.construction`,
      feature,
      status: pass ? ("pass" as const) : ("fail" as const),
      backends,
      detail: `Three.js r180 observation ${JSON.stringify(value)}`
    };
  });
}
