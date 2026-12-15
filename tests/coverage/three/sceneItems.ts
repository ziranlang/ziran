import { THREE } from "./reference.ts";

export function sceneItems() {
  const result: any = {};
  const owner = new THREE.EventDispatcher();
  const messages: string[] = [];
  const second = (e: any) => {
    messages.push(e.type);
  };
  const first = (e: any) => {
    messages.push(e.target === owner ? "owner" : "other");
    owner.removeEventListener("ready", second);
  };
  owner.addEventListener("ready", first);
  owner.addEventListener("ready", first);
  owner.addEventListener("ready", second);
  const event: any = { type: "ready" };
  owner.dispatchEvent(event);
  owner.dispatchEvent(event);
  result.EventDispatcher = [
    messages,
    event.target === null,
    owner.hasEventListener("ready", second)
  ];
  const layer = new THREE.Layers(),
    other = new THREE.Layers();
  layer.enable(4);
  other.set(4);
  const hit = layer.test(other);
  layer.toggle(4);
  layer.disable(0);
  other.enableAll();
  other.disable(10);
  result.Layers = [hit, layer.test(other), layer.mask, other.mask, other.isEnabled(31)];
  const clock = new THREE.Clock(false);
  const idle = clock.getDelta();
  clock.start();
  const ticking = clock.running;
  clock.stop();
  result.Clock = [
    idle,
    ticking,
    clock.running,
    clock.getDelta(),
    clock.autoStart,
    clock.getElapsedTime() >= 0
  ];
  const timer = new THREE.Timer();
  timer.setTimescale(0).update(1000);
  timer.setTimescale(2).update(1125).update(1300);
  result.Timer = [
    Math.round(timer.getDelta() * 1000),
    Math.round(timer.getElapsed() * 1000),
    timer.getTimescale()
  ];
  const root = new THREE.Object3D(),
    joint = new THREE.Bone(),
    tip = new THREE.Bone();
  const source = new THREE.Group();
  source.add(joint);
  root.add(joint);
  joint.add(tip);
  tip.visible = false;
  const visible: string[] = [];
  root.traverseVisible((item: any) => {
    visible.push(item.type);
  });
  result.Object3D = [
    source.children.length,
    root.children.length,
    joint.parent === root,
    visible
  ];
  tip.position.set(1, 2, 3);
  tip.removeFromParent();
  result.Bone = [
    joint.isBone,
    joint.children.length,
    tip.position.y,
    tip.parent === null
  ];
  const light = new THREE.Light("#ffaa00", 2);
  root.add(light);
  light.layers.set(6);
  result.Light = [
    light.isLight,
    light.intensity,
    light.parent === root,
    light.layers.mask
  ];
  const point = new THREE.PointLight("#cc1122", 2, 30, 1.5);
  point.position.set(-2, 4, 6);
  result.PointLight = [point.intensity, point.distance, point.decay, point.position.z];
  const spot = new THREE.SpotLight("#ffffff", 4, 8, 0.2, 0.3, 1);
  spot.position.setScalar(3);
  result.SpotLight = [
    spot.intensity,
    spot.distance,
    spot.angle,
    spot.penumbra,
    spot.decay,
    spot.position.x
  ];
  const ring = new THREE.RingGeometry(0.25, 4, 12, 3, 0.4, 2).parameters;
  result.RingGeometry = [
    ring.innerRadius,
    ring.outerRadius,
    ring.thetaSegments,
    ring.phiSegments,
    ring.thetaStart,
    ring.thetaLength
  ];
  const cyl = new THREE.CylinderGeometry(3, 2, 5, 24, 2, true, 0.25, 5).parameters;
  result.CylinderGeometry = [
    cyl.radiusTop,
    cyl.radiusBottom,
    cyl.height,
    cyl.radialSegments,
    cyl.heightSegments,
    cyl.openEnded,
    cyl.thetaStart,
    cyl.thetaLength
  ];
  const cone = new THREE.ConeGeometry(4, 7).parameters;
  result.ConeGeometry = [
    cone.radius,
    cone.height,
    cone.radialSegments,
    cone.heightSegments,
    cone.openEnded
  ];
  return result;
}
