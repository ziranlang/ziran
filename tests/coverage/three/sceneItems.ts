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
  result["EventDispatcher.prototype.addEventListener"] = messages.slice();
  result["EventDispatcher.prototype.dispatchEvent"] = [
    messages.slice(),
    event.target === null
  ];
  result["EventDispatcher.prototype.hasEventListener"] = [
    owner.hasEventListener("ready", first),
    owner.hasEventListener("ready", second)
  ];
  owner.removeEventListener("ready", first);
  owner.dispatchEvent(event);
  result["EventDispatcher.prototype.removeEventListener"] = [
    messages.length,
    owner.hasEventListener("ready", first)
  ];

  const bits = new THREE.Layers();
  result["Layers.instance.mask"] = [bits.mask, other.mask];
  bits.set(31);
  result["Layers.prototype.set"] = bits.mask;
  bits.enable(33);
  result["Layers.prototype.enable"] = bits.mask;
  result["Layers.prototype.isEnabled"] = [
    bits.isEnabled(1),
    bits.isEnabled(31),
    bits.isEnabled(0)
  ];
  bits.toggle(31);
  result["Layers.prototype.toggle"] = bits.mask;
  result["Layers.prototype.test"] = [bits.test(layer), bits.test(other)];
  bits.enableAll();
  result["Layers.prototype.enableAll"] = bits.mask;
  bits.disable(31);
  result["Layers.prototype.disable"] = bits.mask;
  bits.disableAll();
  result["Layers.prototype.disableAll"] = [bits.mask, bits.test(other)];

  // Compare state and time relationships, independent of scheduling jitter.
  const auto = new THREE.Clock();
  const initial = auto.running;
  const firstDelta = auto.getDelta();
  result["Clock.instance.running"] = [initial, auto.running, clock.running];
  result["Clock.instance.startTime"] = [
    auto.startTime >= 0,
    auto.startTime === auto.oldTime
  ];
  result["Clock.instance.autoStart"] = [auto.autoStart, clock.autoStart];
  result["Clock.prototype.getDelta"] = [firstDelta, auto.getDelta() >= 0, idle];
  result["Clock.instance.oldTime"] = auto.oldTime >= auto.startTime;
  auto.stop();
  result["Clock.prototype.stop"] = [auto.autoStart, auto.running, auto.getDelta()];
  result["Clock.prototype.getElapsedTime"] = [
    auto.getElapsedTime() === auto.elapsedTime,
    auto.getElapsedTime() >= 0
  ];
  auto.elapsedTime = 42;
  auto.start();
  result["Clock.prototype.start"] = [
    auto.running,
    auto.startTime === auto.oldTime,
    auto.elapsedTime
  ];
  result["Clock.instance.elapsedTime"] = [auto.elapsedTime, clock.elapsedTime >= 0];
  auto.stop();
  result["Timer.prototype.getTimescale"] = timer.getTimescale();
  result["Timer.prototype.setTimescale"] = [
    timer.setTimescale(0.5) === timer,
    timer.getTimescale()
  ];
  result["Timer.prototype.update"] = [
    timer.update(1420) === timer,
    Math.round(timer.getDelta() * 1000)
  ];
  result["Timer.prototype.getDelta"] = [
    Math.round(timer.getDelta() * 1000),
    Math.round(timer.getDelta() * 1000)
  ];
  result["Timer.prototype.getElapsed"] = Math.round(timer.getElapsed() * 1000);
  result["Timer.prototype.reset"] = [
    timer.reset() === timer,
    Math.round(timer.getElapsed() * 1000),
    Math.round(timer.getDelta() * 1000)
  ];

  const scene = new THREE.Scene();
  const stage = new THREE.Scene();
  stage.add(new THREE.Group());
  stage.background = new THREE.Color(0x336699);
  stage.environment = new THREE.Texture({ width: 4, height: 2 });
  stage.environment.offset.set(0.25, 0.5);
  stage.fog = new THREE.Fog(0xabc123, 2, 9);
  stage.overrideMaterial = new THREE.MeshBasicMaterial({ opacity: 0.75 });
  stage.backgroundBlurriness = 0.625;
  stage.backgroundIntensity = 2.5;
  stage.environmentIntensity = 0.125;
  stage.backgroundRotation.set(1, -2, 3, "ZYX");
  stage.environmentRotation.set(-1, 4, 2, "YXZ");
  const duplicate: any = stage.clone();
  duplicate.background.setHex(0x112233);
  duplicate.environment.offset.x = 1;
  duplicate.fog.far = 24;
  duplicate.overrideMaterial.opacity = 0.25;
  duplicate.backgroundRotation.x = 7;
  duplicate.environmentRotation.y = 9;
  result["Scene.instance.background"] = [
    scene.background === null,
    stage.background.getHex(),
    duplicate.background.getHex()
  ];
  result["Scene.instance.environment"] = [
    scene.environment === null,
    stage.environment !== duplicate.environment,
    stage.environment.source === duplicate.environment.source,
    stage.environment.offset.toArray(),
    duplicate.environment.offset.toArray()
  ];
  result["Scene.instance.fog"] = [
    scene.fog === null,
    stage.fog.far,
    duplicate.fog.toJSON()
  ];
  result["Scene.instance.overrideMaterial"] = [
    scene.overrideMaterial === null,
    stage.overrideMaterial.opacity,
    duplicate.overrideMaterial.opacity,
    duplicate.overrideMaterial.type
  ];
  result["Scene.instance.backgroundBlurriness"] = [
    scene.backgroundBlurriness,
    duplicate.backgroundBlurriness
  ];
  result["Scene.instance.backgroundIntensity"] = [
    scene.backgroundIntensity,
    duplicate.backgroundIntensity
  ];
  result["Scene.instance.environmentIntensity"] = [
    scene.environmentIntensity,
    duplicate.environmentIntensity
  ];
  result["Scene.instance.backgroundRotation"] = [
    scene.backgroundRotation.toArray(),
    stage.backgroundRotation.toArray(),
    duplicate.backgroundRotation.toArray()
  ];
  result["Scene.instance.environmentRotation"] = [
    scene.environmentRotation.toArray(),
    stage.environmentRotation.toArray(),
    duplicate.environmentRotation.toArray()
  ];
  const shallowScene = new THREE.Scene();
  const angles = shallowScene.environmentRotation;
  const copied = shallowScene.copy(stage, false) === shallowScene;
  const savedFog = shallowScene.fog;
  shallowScene.copy(scene);
  result["Scene.prototype.copy"] = [
    copied,
    shallowScene.children.length,
    duplicate.children[0].parent === duplicate,
    duplicate.children[0] !== stage.children[0],
    savedFog === shallowScene.fog,
    angles === shallowScene.environmentRotation,
    angles.toArray(),
    shallowScene.backgroundIntensity
  ];
  scene.add(source, root);
  result["Group.instance.type"] = source.type;
  result["Scene.instance.type"] = scene.type;
  result["Bone.instance.type"] = joint.type;
  result["Bone.instance.isBone"] = [joint.isBone, tip.isBone];
  result["Object3D.instance.type"] = root.type;
  result["Object3D.instance.isObject3D"] = [root.isObject3D, joint.isObject3D];
  result["Object3D.instance.children"] = [
    root.children.length,
    root.children[0] === joint,
    root.children[1] === light
  ];
  result["Object3D.instance.parent"] = [
    tip.parent === null,
    joint.parent === root,
    root.parent === scene
  ];
  result["Object3D.instance.layers"] = [root.layers.mask, light.layers.mask];
  result["Object3D.instance.visible"] = [root.visible, tip.visible];
  root.position.set(-3, 5, 9);
  result["Object3D.instance.position"] = [
    root.position.x,
    root.position.y,
    root.position.z
  ];
  root.rotation.set(0.5, -1, 2);
  result["Object3D.instance.rotation"] = [
    root.rotation.x,
    root.rotation.y,
    root.rotation.z
  ];
  root.scale.setScalar(2);
  result["Object3D.instance.scale"] = [
    root.scale.x,
    root.scale.y,
    root.scale.z,
    joint.scale.x
  ];
  const defaultName = root.name;
  root.name = "rig";
  joint.name = "arm";
  tip.name = "hand";
  light.name = "fill";
  result["Object3D.instance.name"] = [defaultName, root.name];
  result["Object3D.prototype.add"] = [
    joint.add(tip) === joint,
    tip.parent === joint,
    joint.children.length
  ];
  const visited: string[] = [];
  root.traverse((object: any) => {
    visited.push(object.name);
  });
  result["Object3D.prototype.traverse"] = visited;
  const shown: string[] = [];
  joint.visible = false;
  tip.visible = true;
  root.traverseVisible((object: any) => {
    shown.push(object.name);
  });
  result["Object3D.prototype.traverseVisible"] = shown;
  result["Object3D.prototype.removeFromParent"] = [
    tip.removeFromParent() === tip,
    tip.parent === null,
    joint.children.length
  ];
  result["Object3D.prototype.remove"] = [
    scene.remove(root, source) === scene,
    scene.children.length,
    root.parent === null,
    source.parent === null
  ];

  result["Light.instance.isLight"] = [light.isLight, point.isLight, spot.isLight];
  result["Light.instance.type"] = light.type;
  light.intensity = 0.25;
  result["Light.instance.intensity"] = light.intensity;
  result["PointLight.instance.isPointLight"] = point.isPointLight;
  result["PointLight.instance.type"] = point.type;
  result["PointLight.instance.distance"] = [
    point.distance,
    new THREE.PointLight().distance
  ];
  result["PointLight.instance.decay"] = [point.decay, new THREE.PointLight().decay];
  result["SpotLight.instance.isSpotLight"] = spot.isSpotLight;
  result["SpotLight.instance.type"] = spot.type;
  const defaultSpot = new THREE.SpotLight();
  result["SpotLight.instance.distance"] = [spot.distance, defaultSpot.distance];
  result["SpotLight.instance.decay"] = [spot.decay, defaultSpot.decay];
  result["SpotLight.instance.angle"] = [
    spot.angle,
    Math.round(defaultSpot.angle * 1000000)
  ];
  result["SpotLight.instance.penumbra"] = [spot.penumbra, defaultSpot.penumbra];
  const plainRing = new THREE.RingGeometry();
  const plainCylinder = new THREE.CylinderGeometry();
  const fullCone = new THREE.ConeGeometry(2, 4, 10, 3, true, 1, 4);
  result["RingGeometry.instance.type"] = plainRing.type;
  result["CylinderGeometry.instance.type"] = plainCylinder.type;
  result["ConeGeometry.instance.type"] = fullCone.type;
  result["RingGeometry.instance.parameters"] = [plainRing.parameters, ring];
  result["CylinderGeometry.instance.parameters"] = [plainCylinder.parameters, cyl];
  result["ConeGeometry.instance.parameters"] = [fullCone.parameters, cone];
  result["Group.instance.isGroup"] = source.isGroup;
  result["Scene.instance.isScene"] = scene.isScene;
  result["Object3D.instance.uuid"] = [
    root.uuid.length,
    root.uuid[8],
    root.uuid[13],
    root.uuid[14],
    root.uuid[18],
    "89ab".includes(root.uuid[19]),
    root.uuid[23],
    root.uuid !== joint.uuid,
    root.getObjectByProperty("uuid", joint.uuid) === joint
  ];
  result["Object3D.instance.id"] = [
    Number.isInteger(root.id),
    root.id < joint.id,
    joint.id < tip.id,
    root.id !== source.id
  ];
  root.userData.label = "armature";
  result["Object3D.instance.userData"] = [
    root.userData.label,
    joint.userData.label === undefined,
    root.userData !== joint.userData
  ];
  root.up.set(0, 0, 1);
  result["Object3D.instance.up"] = [root.up.z, joint.up.y, joint.up.z];
  result["Object3D.instance.animations"] = [
    root.animations.length,
    root.animations !== joint.animations
  ];
  root.castShadow = true;
  joint.receiveShadow = true;
  joint.frustumCulled = false;
  tip.renderOrder = 7;
  result["Object3D.instance.castShadow"] = [root.castShadow, joint.castShadow];
  result["Object3D.instance.receiveShadow"] = [root.receiveShadow, joint.receiveShadow];
  result["Object3D.instance.frustumCulled"] = [root.frustumCulled, joint.frustumCulled];
  result["Object3D.instance.renderOrder"] = [root.renderOrder, tip.renderOrder];
  scene.name = "stage";
  scene.add(root, source);
  joint.add(tip);
  source.name = tip.name;
  const ancestors: string[] = [];
  tip.traverseAncestors((parent: any) => {
    ancestors.push(parent.name);
  });
  result["Object3D.prototype.traverseAncestors"] = ancestors;
  result["Object3D.prototype.getObjectById"] = [
    scene.getObjectById(tip.id) === tip,
    scene.getObjectById(scene.id) === scene,
    scene.getObjectById(-1) === undefined
  ];
  result["Object3D.prototype.getObjectByName"] = [
    scene.getObjectByName("hand") === tip,
    source.getObjectByName("hand") === source,
    scene.getObjectByName("missing") === undefined
  ];
  result["Object3D.prototype.getObjectByProperty"] = [
    scene.getObjectByProperty("renderOrder", 7) === tip,
    scene.getObjectByProperty("renderOrder", "7") === undefined,
    scene.getObjectByProperty("userData", joint.userData) === joint,
    scene.getObjectByProperty("parent", null) === scene
  ];
  const matches: any[] = [light];
  const sameTarget = scene.getObjectsByProperty("name", "hand", matches) === matches;
  const bones = scene.getObjectsByProperty("isBone", true);
  result["Object3D.prototype.getObjectsByProperty"] = [
    sameTarget,
    matches.length,
    matches[0] === light,
    matches[1] === tip,
    matches[2] === source,
    bones.length,
    bones[0] === joint,
    bones[1] === tip,
    scene.getObjectsByProperty("visible", false).length
  ];
  const removed: string[] = [];
  root.add(point, spot);
  root.addEventListener("childremoved", (ev: any) => {
    removed.push(ev.child.name);
  });
  joint.addEventListener("removed", () => {
    source.add(point);
    root.add(defaultSpot);
  });
  point.name = "point";
  spot.name = "spot";
  result["Object3D.prototype.clear"] = [
    root.clear() === root,
    removed,
    root.children.length,
    root.children[0] === defaultSpot,
    point.parent === source,
    spot.parent === null,
    joint.parent === null
  ];

  const originalPoint = point.power;
  point.power = 12;
  result["PointLight.prototype.power"] = [
    Math.round(originalPoint * 1000000),
    Math.round(point.intensity * 1000000),
    Math.round(point.power * 1000000)
  ];
  const originalSpot = spot.power;
  spot.power = 12;
  result["SpotLight.prototype.power"] = [
    Math.round(originalSpot * 1000000),
    Math.round(spot.intensity * 1000000),
    Math.round(spot.power * 1000000)
  ];
  spot.target.position.set(3, 2, 1);
  result["SpotLight.instance.target"] = [
    spot.target.type,
    spot.target.position.x,
    defaultSpot.target.position.x,
    spot.target.parent === null
  ];
  result["SpotLight.instance.map"] = spot.map === null;
  const objectField = "Object3D.instance.",
    objectMethod = "Object3D.prototype.";
  function coordinates(values: number[]) {
    return values.map((x) => Math.round(1e8 * x) + 0);
  }
  const timed = new THREE.Timer();
  const events: string[] = [];
  let handler: any = null;
  const page: any = {
    hidden: false,
    addEventListener: (name: string, fn: any) => {
      events.push(name);
      handler = fn;
    },
    removeEventListener: (name: string, fn: any) => {
      events.push(fn === handler ? name : "wrong");
      handler = null;
    }
  };
  timed.setTimescale(0).update(1000).setTimescale(1).update(1100);
  timed.connect(page);
  page.hidden = true;
  timed.update(2200);
  result["Timer.prototype.connect"] = [
    events.slice(),
    timed.getDelta(),
    timed.getElapsed()
  ];
  page.hidden = false;
  handler();
  timed.disconnect();
  timed.setTimescale(0).update(2300).setTimescale(1).update(2400);
  result["Timer.prototype.disconnect"] = [
    handler === null,
    events.slice(),
    timed.getDelta()
  ];
  timed.connect(page);
  timed.dispose();
  result["Timer.prototype.dispose"] = [handler === null, events];
  const oriented: any = new THREE.Object3D(),
    q = oriented.quaternion;
  const localAxis = new THREE.Vector3(0, 1, 0),
    worldAxis = new THREE.Vector3(1, 0, 0);
  const identityQ = q.toArray();
  oriented.rotation.x = 0.7;
  const fromX = coordinates(q.toArray());
  q.identity();
  result[objectField + "quaternion"] = [
    identityQ,
    fromX,
    oriented.rotation.x + 0,
    1 / oriented.rotation.x < 0,
    q === oriented.quaternion
  ];
  oriented.setRotationFromAxisAngle(localAxis, 0.8);
  result[objectMethod + "setRotationFromAxisAngle"] = coordinates(q.toArray());
  oriented.setRotationFromEuler(new THREE.Euler(0.1, -0.2, 0.5, "ZYX"));
  result[objectMethod + "setRotationFromEuler"] = coordinates(q.toArray());
  const sourceQ = q.clone();
  oriented.setRotationFromQuaternion(sourceQ);
  sourceQ.identity();
  result[objectMethod + "setRotationFromQuaternion"] = [
    coordinates(q.toArray()),
    coordinates([oriented.rotation.x, oriented.rotation.y, oriented.rotation.z])
  ];
  result[objectMethod + "rotateOnAxis"] = [
    oriented.rotateOnAxis(localAxis, 0.75) === oriented,
    coordinates(q.toArray())
  ];
  result[objectMethod + "rotateOnWorldAxis"] = [
    oriented.rotateOnWorldAxis(worldAxis, -0.25) === oriented,
    coordinates(q.toArray())
  ];
  result[objectMethod + "applyQuaternion"] = [
    oriented.applyQuaternion(sourceQ.setFromAxisAngle(localAxis, 0.25)) === oriented,
    coordinates(q.toArray())
  ];
  const mount = new THREE.Group();
  mount.rotation.set(0.2, 0.3, -0.4, "YXZ");
  mount.add(oriented);
  result[objectMethod + "getWorldQuaternion"] = [
    oriented.getWorldQuaternion(sourceQ) === sourceQ,
    coordinates(sourceQ.toArray())
  ];
  const hooks: any = oriented;
  for (const name of [
    "onBeforeRender",
    "onAfterRender",
    "onBeforeShadow",
    "onAfterShadow"
  ]) {
    const untouched = hooks[name]() === undefined;
    const log: number[] = [];
    hooks[name] = (n: number) => {
      log.push(n);
    };
    hooks[name](4);
    result[objectMethod + name] = [untouched, log];
  }
  for (const name of ["customDepthMaterial", "customDistanceMaterial"]) {
    const absent = hooks[name] === undefined;
    const material = new THREE.MeshDepthMaterial();
    hooks[name] = material;
    result[objectField + name] = [
      absent,
      hooks[name] === material,
      new THREE.Object3D().customDepthMaterial === undefined
    ];
  }
  const emptyHits: any[] = [];
  result[objectMethod + "raycast"] = [
    oriented.raycast(new THREE.Raycaster(), emptyHits) === undefined,
    emptyHits.length
  ];
  const prior = new THREE.Object3D();
  const oldUp = THREE.Object3D.DEFAULT_UP;
  const automatic = THREE.Object3D.DEFAULT_MATRIX_AUTO_UPDATE;
  const automaticWorld = THREE.Object3D.DEFAULT_MATRIX_WORLD_AUTO_UPDATE;
  THREE.Object3D.DEFAULT_UP = new THREE.Vector3(0, 0, -1);
  THREE.Object3D.DEFAULT_MATRIX_AUTO_UPDATE = false;
  THREE.Object3D.DEFAULT_MATRIX_WORLD_AUTO_UPDATE = false;
  const configured = new THREE.Group();
  configured.up.x = 5;
  result["Object3D.DEFAULT_UP"] = [
    oldUp.toArray(),
    prior.up.toArray(),
    configured.up.toArray(),
    THREE.Object3D.DEFAULT_UP.toArray()
  ];
  result["Object3D.DEFAULT_MATRIX_AUTO_UPDATE"] = [
    automatic,
    prior.matrixAutoUpdate,
    configured.matrixAutoUpdate
  ];
  result["Object3D.DEFAULT_MATRIX_WORLD_AUTO_UPDATE"] = [
    automaticWorld,
    prior.matrixWorldAutoUpdate,
    configured.matrixWorldAutoUpdate
  ];
  THREE.Object3D.DEFAULT_UP = oldUp;
  THREE.Object3D.DEFAULT_MATRIX_AUTO_UPDATE = automatic;
  THREE.Object3D.DEFAULT_MATRIX_WORLD_AUTO_UPDATE = automaticWorld;
  const frame = new THREE.Object3D(),
    moving = new THREE.Object3D(),
    child = new THREE.Object3D();
  frame.add(moving);
  moving.add(child);
  frame.position.set(4, 1, -8);
  frame.rotation.set(0, Math.PI / 2, 0);
  frame.scale.setScalar(2);
  moving.position.set(3, -1, 1);
  moving.scale.set(-2, 3, 4);
  child.position.set(1, 2, 3);
  const originalMatrix = moving.matrix;
  const originalWorld = moving.matrixWorld;
  const pending = [moving.matrixWorldNeedsUpdate];
  moving.updateMatrix();
  pending.push(moving.matrixWorldNeedsUpdate);
  result[objectField + "matrix"] = [
    originalMatrix === moving.matrix,
    coordinates(originalMatrix.elements)
  ];
  result[objectMethod + "updateMatrix"] = [
    coordinates(moving.matrix.elements),
    coordinates(moving.matrixWorld.elements)
  ];
  frame.updateMatrixWorld();
  pending.push(moving.matrixWorldNeedsUpdate);
  result[objectField + "matrixWorldNeedsUpdate"] = pending;
  result[objectField + "matrixWorld"] = [
    originalWorld === moving.matrixWorld,
    coordinates(originalWorld.elements)
  ];
  result[objectMethod + "updateMatrixWorld"] = [
    coordinates(frame.matrixWorld.elements),
    coordinates(child.matrixWorld.elements)
  ];
  frame.position.x = -7;
  moving.updateWorldMatrix(true, false);
  const staleChild = coordinates(child.matrixWorld.elements);
  moving.updateWorldMatrix(false, true);
  result[objectMethod + "updateWorldMatrix"] = [
    coordinates(frame.matrixWorld.elements),
    coordinates(moving.matrixWorld.elements),
    staleChild,
    coordinates(child.matrixWorld.elements)
  ];
  const outVector = new THREE.Vector3();
  result[objectMethod + "getWorldPosition"] = [
    child.getWorldPosition(outVector) === outVector,
    coordinates(outVector.toArray())
  ];
  result[objectMethod + "getWorldScale"] = [
    moving.getWorldScale(outVector) === outVector,
    coordinates(outVector.toArray())
  ];
  result[objectMethod + "getWorldDirection"] = [
    moving.getWorldDirection(outVector) === outVector,
    coordinates(outVector.toArray())
  ];
  const at = new THREE.Vector3(-2, 0.5, 7);
  result[objectMethod + "localToWorld"] = [
    moving.localToWorld(at) === at,
    coordinates(at.toArray())
  ];
  result[objectMethod + "worldToLocal"] = [
    moving.worldToLocal(at) === at,
    coordinates(at.toArray())
  ];
  const manual = new THREE.Object3D();
  const localAuto = manual.matrixAutoUpdate,
    worldAuto = manual.matrixWorldAutoUpdate;
  manual.matrixAutoUpdate = false;
  manual.position.set(10, 20, 30);
  manual.matrix.makeTranslation(3, 4, 5);
  manual.updateMatrixWorld(true);
  result[objectField + "matrixAutoUpdate"] = [
    localAuto,
    manual.matrix.elements.slice(),
    manual.matrixWorld.elements.slice()
  ];
  manual.matrixWorldAutoUpdate = false;
  manual.matrix.makeTranslation(30, 40, 50);
  manual.updateMatrixWorld(true);
  result[objectField + "matrixWorldAutoUpdate"] = [
    worldAuto,
    manual.matrix.elements.slice(),
    manual.matrixWorld.elements.slice()
  ];
  const viewer = new THREE.Camera();
  frame.add(viewer);
  viewer.position.set(0, 1, 2);
  frame.position.z = -5;
  viewer.updateWorldMatrix(true, false);
  result["Camera.prototype.updateWorldMatrix"] = [
    coordinates(viewer.matrixWorld.elements),
    coordinates(viewer.matrixWorldInverse.elements)
  ];
  const aimed = new THREE.Object3D();
  aimed.position.set(2, -3, 5);
  aimed.lookAt(new THREE.Vector3(3, 1, 7));
  result[objectMethod + "lookAt"] = [
    coordinates(aimed.getWorldDirection(outVector).toArray()),
    coordinates([aimed.rotation.x, aimed.rotation.y, aimed.rotation.z])
  ];
  const rig = new THREE.Group();
  rig.rotation.set(0.25, 0.5, -0.15);
  rig.position.set(1, 2, 3);
  rig.add(aimed);
  aimed.lookAt(-2, 6, 7);
  result[objectMethod + "lookAt"].push(
    coordinates(aimed.getWorldDirection(outVector).toArray())
  );
  aimed.position.z += 12;
  result[objectMethod + "lookAt"].push(
    coordinates(aimed.getWorldDirection(outVector).toArray())
  );
  const shift = new THREE.Object3D();
  shift.rotation.set(0, Math.PI / 2, 0);
  shift.scale.set(4, 5, 6);
  result[objectMethod + "translateOnAxis"] = [
    shift.translateOnAxis(new THREE.Vector3(0.6, 0.8, 0), 5) === shift,
    coordinates(shift.position.toArray())
  ];
  result[objectMethod + "translateX"] = [
    shift.translateX(5) === shift,
    coordinates(shift.position.toArray())
  ];
  result[objectMethod + "translateY"] = [
    shift.translateY(-3) === shift,
    coordinates(shift.position.toArray())
  ];
  result[objectMethod + "translateZ"] = [
    shift.translateZ(2) === shift,
    coordinates(shift.position.toArray())
  ];
  const transformed = new THREE.Object3D();
  transformed.position.set(2, 4, 6);
  transformed.scale.set(2, 3, 4);
  const transform = new THREE.Matrix4().makeRotationZ(Math.PI / 3);
  transformed.applyMatrix4(transform);
  result[objectMethod + "applyMatrix4"] = [
    coordinates(transformed.matrix.elements),
    coordinates(transformed.position.toArray()),
    coordinates(transformed.scale.toArray()),
    coordinates(transformed.getWorldDirection(outVector).toArray())
  ];
  transformed.setRotationFromMatrix(new THREE.Matrix4().makeRotationX(-0.75));
  result[objectMethod + "setRotationFromMatrix"] = coordinates(
    transformed.getWorldDirection(outVector).toArray()
  );
  for (const method of ["rotateX", "rotateY", "rotateZ"]) {
    const turned: any = new THREE.Object3D();
    turned.rotation.set(0.4, 0.2, -0.3);
    const returned = turned[method](0.7);
    turned.updateMatrix();
    result[objectMethod + method] = [
      returned === turned,
      coordinates(turned.matrix.elements)
    ];
  }
  const otherParent = new THREE.Object3D();
  otherParent.position.set(1, 2, 3);
  otherParent.rotation.set(0, 0, 0.5);
  const beforeAttach = coordinates(child.getWorldPosition(outVector).toArray());
  result[objectMethod + "attach"] = [
    otherParent.attach(child) === otherParent,
    child.parent === otherParent,
    moving.children.length,
    beforeAttach,
    coordinates(child.getWorldPosition(outVector).toArray())
  ];
  const subject = new THREE.Object3D(),
    attached = new THREE.Group();
  subject.name = "pivot";
  subject.userData = { details: { radius: 4 } };
  subject.layers.set(3);
  subject.position.set(3, -5, 2);
  subject.updateMatrixWorld();
  attached.name = "child";
  subject.add(attached);
  const deep = subject.clone(),
    shallow = subject.clone(false);
  deep.userData.details.radius = 6;
  result["Object3D.prototype.clone"] = [
    deep !== subject,
    deep.uuid !== subject.uuid,
    deep.name,
    deep.layers.mask,
    deep.position.toArray(),
    deep.matrixWorld.elements.slice(12, 15),
    deep.getObjectByName("child") !== attached,
    deep.getObjectByName("child")!.parent === deep,
    subject.userData.details.radius,
    shallow.children.length
  ];
  const destination = new THREE.Object3D(),
    destId = destination.id;
  result["Object3D.prototype.copy"] = [
    destination.copy(subject) === destination,
    destination.id === destId,
    destination.getObjectByName("child")!.parent === destination,
    destination.position !== subject.position,
    destination.position.toArray()
  ];
  result["Object3D.instance.modelViewMatrix"] = [
    subject.modelViewMatrix !== deep.modelViewMatrix,
    subject.modelViewMatrix.elements.slice()
  ];
  result["Object3D.instance.normalMatrix"] = [
    subject.normalMatrix !== deep.normalMatrix,
    subject.normalMatrix.elements.slice()
  ];
  const baseLight: any = new THREE.Light("#442211", 1.5);
  result["Light.instance.color"] = [
    baseLight.color.getHex(),
    baseLight.color.set(0x134679) === baseLight.color,
    baseLight.color.getHex()
  ];
  result["Light.prototype.dispose"] = [
    baseLight.dispose() === undefined,
    baseLight.color.getHex()
  ];
  function copyLamp(name: string, source: any, dest: any) {
    source.position.set(-1, 3, 7);
    source.name = "key";
    const copied = dest.copy(source) === dest;
    source.color.set(0x55cc33);
    const snapshot = [
      copied,
      dest.name,
      dest.position.toArray(),
      dest.color !== source.color,
      dest.color.getHex(),
      dest.intensity
    ];
    result[name + ".prototype.copy"] = snapshot;
    return snapshot;
  }
  copyLamp("Light", baseLight, new THREE.Light("#ffffff", 1));
  function cast(name: string, src: any, dst: any) {
    const shadow = src.shadow;
    result[name + ".instance.shadow"] = [
      shadow["is" + name + "Shadow"],
      shadow.camera.type,
      shadow.camera.near,
      shadow.camera.far,
      shadow.mapSize.toArray(),
      shadow.bias,
      shadow.normalBias,
      shadow.radius,
      shadow.blurSamples,
      shadow.autoUpdate,
      shadow.needsUpdate
    ];
    shadow.mapSize.set(256, 128);
    shadow.bias = 0.125;
    shadow.camera.near = 2;
    if (src.target) {
      src.target.position.set(9, 5, 2);
    }
    const events: string[] = [];
    shadow.map = {
      dispose() {
        events.push("map");
      }
    };
    shadow.mapPass = {
      dispose() {
        events.push("pass");
      }
    };
    const snapshot = copyLamp(name, src, dst);
    shadow.mapSize.set(64, 64);
    shadow.camera.near = 3;
    snapshot.push(
      dst.shadow !== shadow,
      dst.shadow.camera !== shadow.camera,
      dst.shadow.camera.near,
      dst.shadow.mapSize.toArray(),
      dst.shadow.bias,
      dst.shadow.map === null
    );
    if (src.target) {
      snapshot.push(dst.target !== src.target, dst.target.position.toArray());
    }
    if (src.isSpotLight) {
      snapshot.push(dst.angle, dst.penumbra, dst.shadow.focus);
    }
    if (!src.isDirectionalLight) {
      snapshot.push(dst.distance, dst.decay);
    }
    dst.dispose();
    const before = events.length;
    src.dispose();
    result[name + ".prototype.dispose"] = [before, events];
  }
  cast(
    "DirectionalLight",
    new THREE.DirectionalLight("#bb9933", 2),
    new THREE.DirectionalLight()
  );
  cast(
    "PointLight",
    new THREE.PointLight("#220055", 3, 14, 1.5),
    new THREE.PointLight()
  );
  cast(
    "SpotLight",
    new THREE.SpotLight("#aa2244", 4, 13, 0.5, 0.2, 1),
    new THREE.SpotLight()
  );
  const hemi: any = new THREE.HemisphereLight("#55aaff", "#123456", 2),
    hemiCopy: any = new THREE.HemisphereLight();
  result["HemisphereLight.instance.groundColor"] = [
    hemi.groundColor.getHex(),
    hemiCopy.groundColor.getHex()
  ];
  const hemiState = copyLamp("HemisphereLight", hemi, hemiCopy);
  hemi.groundColor.set(0);
  hemiState.push(hemiCopy.groundColor.getHex());
  const areaCopy: any = new THREE.RectAreaLight();
  copyLamp("RectAreaLight", new THREE.RectAreaLight("#9933aa", 3, 2, 6), areaCopy).push(
    areaCopy.width,
    areaCopy.height,
    areaCopy.power
  );
  const sourceProbe: any = new THREE.LightProbe(),
    targetProbe: any = new THREE.LightProbe();
  sourceProbe.sh.coefficients[3].set(2, 4, 6);
  const probeState = copyLamp("LightProbe", sourceProbe, targetProbe);
  sourceProbe.sh.coefficients[3].setScalar(0);
  probeState.push(targetProbe.sh.coefficients[3].toArray());
  return result;
}
