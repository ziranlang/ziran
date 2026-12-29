import * as THREE from "three";

// Only names enter the Ziran probe. All values come from the public C-backed
// entry at execution time. Aliases and empty strings must survive the bridge.
const enumerationNames = new Set([
  "MOUSE",
  "TOUCH",
  "TimestampQuery",
  "InterpolationSamplingMode",
  "InterpolationSamplingType"
]);
export const constants = Object.entries(THREE).filter(
  ([key, value]) =>
    typeof value === "string" || typeof value === "number" || enumerationNames.has(key)
);

// Compare observer values, not private object layouts. The portable descriptors
// become ordinary Fiber nodes, so geometry and light inputs live on props.
export function base(): Record<string, unknown> {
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
  const original = diffuse.color.getHexString();
  diffuse.color.set(0x2244cc);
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
    MeshLambertMaterial: ["#" + original, "#" + diffuse.color.getHexString()],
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

// Both the standalone benchmark and the full coverage run execute this body.
export const baseSource = `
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
 const original=diffuse.props.color();
 diffuse.color.set(0x2244cc);
 const observations:any={};
 ${constants.map(([name]) => `observations.${name} = THREE.${name};`).join("\n ")}
 print(JSON.stringify(observations));
 print(JSON.stringify({
  Vector2:[a.x,a.y],Vector3:[b.x,b.y,b.z],
  Scene:[scene.type,scene.children.length,scene.children[0].type],
  Group:[group.position.x,group.position.z,group.rotation.y,group.scale.y,group.children[0].type],
  Mesh:[mesh.type,mesh.geometry===box,mesh.material===ink,mesh.visible],
  BoxGeometry:[box.parameters.width,box.parameters.height,box.parameters.depth],
  PlaneGeometry:[plane.parameters.width,plane.parameters.height],
  SphereGeometry:[sphere.parameters.radius,sphere.parameters.widthSegments,sphere.parameters.heightSegments],
  CircleGeometry:[circle.parameters.radius,circle.parameters.segments],
  MeshBasicMaterial:[basic.props.opacity(),basic.props.transparent()],MeshLambertMaterial:[original,diffuse.props.color()],
  MeshStandardMaterial:[ink.props.color(),ink.props.roughness(),ink.props.metalness()],
  Shape:shape.getPoints().flatMap((point:any)=>[point.x,point.y]),ShapeGeometry:[flat.children[0].props.array.length/3,flat.children[3].props.array.length],
  ExtrudeGeometry:[min,max,raised.children[3].props.array.length/3],
  AmbientLight:ambient.props.intensity(),DirectionalLight:[sun.props.intensity(),sun.position.y],HemisphereLight:[sky.props.groundColor(),sky.props.intensity()]
 }));`;
