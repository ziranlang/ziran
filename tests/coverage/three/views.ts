import { THREE } from "./reference.ts";

export function views() {
  const result: any = {};
  // Exercise each public button code and its aliases as lookup keys, as in
  // a camera controller. The base probe also compares the entire objects.
  const mouse = THREE.MOUSE;
  const gestures = [mouse.ROTATE, mouse.DOLLY, mouse.PAN];
  result["MOUSE.LEFT"] = [mouse.LEFT, gestures[mouse.LEFT]];
  result["MOUSE.MIDDLE"] = [mouse.MIDDLE, gestures[mouse.MIDDLE]];
  result["MOUSE.RIGHT"] = [mouse.RIGHT, gestures[mouse.RIGHT]];
  result["MOUSE.ROTATE"] = [mouse.ROTATE, mouse.ROTATE === mouse.LEFT];
  result["MOUSE.DOLLY"] = [mouse.DOLLY, mouse.DOLLY === mouse.MIDDLE];
  result["MOUSE.PAN"] = [mouse.PAN, mouse.PAN === mouse.RIGHT];
  const touch = THREE.TOUCH;
  result["TOUCH.ROTATE"] = touch.ROTATE;
  result["TOUCH.PAN"] = touch.PAN;
  result["TOUCH.DOLLY_PAN"] = touch.DOLLY_PAN;
  result["TOUCH.DOLLY_ROTATE"] = touch.DOLLY_ROTATE;
  const p = new THREE.Vector3();
  const base = new THREE.Camera();
  base.position.set(0, 0, 4);
  base.lookAt(0, 0, 0);
  base.updateMatrixWorld();
  result.Camera = [base.matrixWorldInverse.elements[14], base.getWorldDirection(p).z];
  const camera = new THREE.PerspectiveCamera(60, 2, 1, 99);
  camera.setFocalLength(35);
  camera.zoom = 2;
  camera.updateProjectionMatrix();
  const size = camera.getViewSize(8, new THREE.Vector2());
  result.PerspectiveCamera = [
    Math.round(camera.getFocalLength() * 1000),
    Math.round(camera.getEffectiveFOV() * 1000),
    Math.round(size.x * 1000),
    Math.round(size.y * 1000),
    camera.getFilmHeight()
  ];
  const ortho = new THREE.OrthographicCamera(-4, 4, 2, -2, 1, 9);
  ortho.zoom = 2;
  ortho.setViewOffset(400, 200, 100, 0, 200, 100);
  const projection = ortho.projectionMatrix.elements;
  result.OrthographicCamera = [
    projection[0],
    projection[5],
    projection[13],
    projection[14],
    ortho.projectionMatrixInverse.elements[0]
  ];
  const right = new THREE.PerspectiveCamera(90, 1, 1, 20);
  right.position.set(10, 0, 0);
  right.updateMatrixWorld();
  const pair = new THREE.ArrayCamera([camera, right]);
  const frusta = new THREE.FrustumArray();
  const pick = new THREE.Raycaster();
  pick.setFromCamera(new THREE.Vector2(0, 0), pair.cameras[1]);
  result.ArrayCamera = [
    pick.ray.origin.x,
    pick.ray.direction.z,
    frusta.containsPoint(new THREE.Vector3(10, 0, -3), pair),
    frusta.containsPoint(new THREE.Vector3(5, 0, -3), pair),
    pair.cameras[1] === right
  ];
  const stereo = new THREE.StereoCamera();
  stereo.eyeSep = 0.125;
  stereo.update(right);
  result.StereoCamera = [
    stereo.cameraL.matrixWorld.elements[12],
    stereo.cameraR.matrixWorld.elements[12],
    Math.round(stereo.cameraL.projectionMatrix.elements[8] * 100000),
    stereo.cameraR.layers.mask
  ];
  const cube = new THREE.CubeCamera(1, 64, new THREE.WebGLCubeRenderTarget(8));
  cube.coordinateSystem = THREE.WebGLCoordinateSystem;
  cube.updateCoordinateSystem();
  const faces: any = cube.children;
  result.CubeCamera = [
    faces.length,
    faces[0].up.y,
    faces[2].up.z,
    faces[5].getWorldDirection(p).z,
    faces[0].layers === cube.layers
  ];
  const controls = new THREE.Controls(camera);
  const surface = { width: 320 };
  controls.connect(surface);
  let changes = 0;
  controls.addEventListener("change", () => {
    changes++;
  });
  controls.dispatchEvent({ type: "change" });
  result.Controls = [
    controls.domElement === surface,
    controls.object === camera,
    changes
  ];
  const controller = new THREE.WebXRController();
  const grip = controller.getGripSpace();
  const ray = controller.getTargetRaySpace();
  let connected = 0;
  grip.addEventListener("connected", () => {
    connected++;
  });
  ray.addEventListener("connected", () => {
    connected++;
  });
  const source = { handedness: "left" };
  controller.connect(source);
  grip.visible = true;
  controller.disconnect(source);
  const tracker: any = new THREE.WebXRController();
  const aim = tracker.getTargetRaySpace(),
    held = tracker.getGripSpace(),
    handSpace = tracker.getHandSpace();
  const poseEvents: any[] = [];
  aim.addEventListener("move", () => poseEvents.push("move"));
  handSpace.addEventListener("pinchstart", (e: any) =>
    poseEvents.push(e.type, e.handedness)
  );
  handSpace.addEventListener("pinchend", (e: any) =>
    poseEvents.push(e.type, e.handedness)
  );
  const origin = {};
  const device: any = { gripSpace: {}, targetRaySpace: {}, handedness: "left" };
  let span = 0.01;
  const poseAt = (x: number) => ({
    transform: { matrix: new THREE.Matrix4().makeTranslation(x, 2, 3).toArray() },
    radius: 0.004
  });
  const frame = {
    session: { visibilityState: "visible" },
    getPose: (space: any, ref: any) =>
      space === device.gripSpace && ref === origin
        ? { ...poseAt(4), linearVelocity: { x: 1, y: 2, z: 3 } }
        : null,
    getJointPose: (space: any) => poseAt(space.jointName === "thumb-tip" ? 0 : span)
  };
  const tracked: any[] = [
    tracker.update(device, frame, origin) === tracker,
    aim.position.toArray(),
    held.visible,
    aim.visible,
    aim.hasLinearVelocity,
    held.linearVelocity.toArray(),
    held.hasAngularVelocity
  ];
  device.hand = {
    values: () => [{ jointName: "index-finger-tip" }, { jointName: "thumb-tip" }]
  };
  for (const gap of [0.01, 0.02, 0.03]) {
    span = gap;
    tracker.update(device, frame, origin);
    tracked.push(
      handSpace.visible,
      handSpace.inputState.pinching,
      handSpace.children.length,
      held.visible,
      handSpace.joints["thumb-tip"].jointRadius
    );
  }
  frame.session.visibilityState = "visible-blurred";
  tracker.update(device, frame, origin);
  result["WebXRController.prototype.update"] = [
    tracked,
    poseEvents,
    aim.visible,
    held.visible,
    handSpace.visible
  ];
  result.WebXRController = [
    connected,
    grip.visible,
    controller.getGripSpace() === grip
  ];
  const lod = new THREE.LOD();
  const high = new THREE.Group();
  const low = new THREE.Group();
  lod.addLevel(low, -20, 0.1);
  lod.addLevel(high, 0);
  result.LOD = [
    lod.levels[0].object === high,
    lod.getObjectForDistance(19) === low,
    lod.getObjectForDistance(12) === high,
    lod.removeLevel(20),
    lod.children.length
  ];
  const light = new THREE.RectAreaLight("#ffaa88", 2, 4, 5);
  light.position.set(2, 1, 7);
  const other = light.clone();
  light.width = 8;
  light.position.setScalar(0);
  result.RectAreaLight = [
    other.width,
    other.height,
    other.intensity,
    other.position.toArray()
  ];
  const probe = new THREE.LightProbe();
  const values = new THREE.SphericalHarmonics3().toArray();
  values[5] = 3.5;
  probe.fromJSON({ sh: values, intensity: 2.5 });
  values[5] = 0;
  result.LightProbe = [probe.sh.coefficients[1].z, probe.intensity];
  const fixed = (v: number) => Math.round(v * 1000000);
  const parent = new THREE.Group();
  parent.position.set(3, -2, 1);
  parent.add(base);
  base.lookAt(3, -2, 0);
  base.getWorldDirection(p);
  base.updateMatrixWorld();
  result["Camera.prototype.updateMatrixWorld"] = base.matrixWorld.elements.slice(
    12,
    15
  );
  result["Camera.instance.matrixWorldInverse"] = base.matrixWorldInverse.elements.slice(
    12,
    15
  );
  result["Camera.prototype.getWorldDirection"] = [base.getWorldDirection(p) === p, p.z];
  result["Camera.prototype.reversedDepth"] = base.reversedDepth;
  result["Camera.instance.type"] = base.type;
  result["Camera.instance.isCamera"] = base.isCamera;
  result["Camera.instance.coordinateSystem"] = base.coordinateSystem;
  base.projectionMatrix.makeScale(3, 4, 5);
  base.projectionMatrixInverse.copy(base.projectionMatrix).invert();
  result["Camera.instance.projectionMatrix"] = base.projectionMatrix.elements[5];
  result["Camera.instance.projectionMatrixInverse"] =
    base.projectionMatrixInverse.elements[5];

  const min = new THREE.Vector2(),
    max = new THREE.Vector2();
  camera.filmGauge = 42;
  camera.filmOffset = 3;
  camera.setFocalLength(21);
  result["PerspectiveCamera.prototype.setFocalLength"] = fixed(camera.fov);
  result["PerspectiveCamera.prototype.getFocalLength"] = fixed(camera.getFocalLength());
  result["PerspectiveCamera.prototype.getFilmWidth"] = camera.getFilmWidth();
  result["PerspectiveCamera.prototype.getFilmHeight"] = camera.getFilmHeight();
  result["PerspectiveCamera.prototype.getEffectiveFOV"] = fixed(
    camera.getEffectiveFOV()
  );
  camera.setViewOffset(320, 480, 16, 120, 120, 90);
  const crop = camera.view;
  camera.setViewOffset(320, 480, 64, 70, 200, 120);
  result["PerspectiveCamera.prototype.setViewOffset"] = [
    camera.view === crop,
    fixed(camera.projectionMatrix.elements[8]),
    fixed(camera.projectionMatrix.elements[9])
  ];
  result["PerspectiveCamera.instance.view"] = [
    crop?.offsetX,
    crop?.offsetY,
    crop?.width,
    crop?.height,
    crop?.enabled
  ];
  camera.getViewBounds(9, min, max);
  result["PerspectiveCamera.prototype.getViewBounds"] = [
    fixed(min.x),
    fixed(min.y),
    fixed(max.x),
    fixed(max.y)
  ];
  result["PerspectiveCamera.prototype.getViewSize"] = [
    camera.getViewSize(9, size) === size,
    fixed(size.x),
    fixed(size.y)
  ];
  camera.clearViewOffset();
  result["PerspectiveCamera.prototype.clearViewOffset"] = [
    crop?.enabled,
    fixed(camera.projectionMatrix.elements[8])
  ];
  camera.coordinateSystem = THREE.WebGPUCoordinateSystem;
  camera.updateProjectionMatrix();
  result["PerspectiveCamera.prototype.updateProjectionMatrix"] = [
    fixed(camera.projectionMatrix.elements[10]),
    fixed(camera.projectionMatrixInverse.elements[11])
  ];
  result["PerspectiveCamera.instance.type"] = camera.type;
  result["PerspectiveCamera.instance.isPerspectiveCamera"] = camera.isPerspectiveCamera;
  result["PerspectiveCamera.instance.fov"] = fixed(camera.fov);
  result["PerspectiveCamera.instance.aspect"] = camera.aspect;
  result["PerspectiveCamera.instance.filmGauge"] = camera.filmGauge;
  result["PerspectiveCamera.instance.filmOffset"] = camera.filmOffset;
  result["PerspectiveCamera.instance.near"] = camera.near;
  result["PerspectiveCamera.instance.far"] = camera.far;
  result["PerspectiveCamera.instance.zoom"] = camera.zoom;
  result["PerspectiveCamera.instance.focus"] = camera.focus;

  const tile = ortho.view;
  ortho.setViewOffset(400, 200, 50, 50, 100, 100);
  result["OrthographicCamera.prototype.setViewOffset"] = [
    tile === ortho.view,
    projection[12],
    projection[5]
  ];
  result["OrthographicCamera.instance.view"] = [
    tile?.offsetX,
    tile?.offsetY,
    tile?.enabled
  ];
  ortho.clearViewOffset();
  result["OrthographicCamera.prototype.clearViewOffset"] = [
    tile?.enabled,
    projection[0]
  ];
  ortho.right = 12;
  ortho.bottom = -6;
  ortho.updateProjectionMatrix();
  result["OrthographicCamera.prototype.updateProjectionMatrix"] = [
    projection[0],
    projection[5],
    projection[12],
    projection[13]
  ];
  result["OrthographicCamera.instance.type"] = ortho.type;
  result["OrthographicCamera.instance.isOrthographicCamera"] =
    ortho.isOrthographicCamera;
  result["OrthographicCamera.instance.left"] = ortho.left;
  result["OrthographicCamera.instance.right"] = ortho.right;
  result["OrthographicCamera.instance.top"] = ortho.top;
  result["OrthographicCamera.instance.bottom"] = ortho.bottom;
  result["OrthographicCamera.instance.near"] = ortho.near;
  result["OrthographicCamera.instance.far"] = ortho.far;
  result["OrthographicCamera.instance.zoom"] = ortho.zoom;
  result["ArrayCamera.instance.cameras"] = [
    pair.cameras.length,
    pair.cameras[0] === camera
  ];
  result["ArrayCamera.instance.isArrayCamera"] = pair.isArrayCamera;
  result["ArrayCamera.instance.isMultiViewCamera"] = pair.isMultiViewCamera;
  stereo.aspect = 0.5;
  right.focus = 6;
  stereo.update(right);
  result["StereoCamera.prototype.update"] = [
    fixed(stereo.cameraR.projectionMatrix.elements[0]),
    fixed(stereo.cameraL.projectionMatrix.elements[8])
  ];
  result["StereoCamera.instance.cameraL"] = [
    stereo.cameraL.layers.mask,
    stereo.cameraL.matrixWorld.elements[12]
  ];
  result["StereoCamera.instance.cameraR"] = [
    stereo.cameraR.layers.mask,
    stereo.cameraR.matrixWorld.elements[12]
  ];
  result["StereoCamera.instance.type"] = stereo.type;
  result["StereoCamera.instance.eyeSep"] = stereo.eyeSep;
  result["StereoCamera.instance.aspect"] = stereo.aspect;
  cube.coordinateSystem = THREE.WebGPUCoordinateSystem;
  cube.updateCoordinateSystem();
  result["CubeCamera.prototype.updateCoordinateSystem"] = [
    faces[0].getWorldDirection(p).x,
    faces[1].up.y,
    faces[3].up.z
  ];
  result["CubeCamera.instance.coordinateSystem"] = cube.coordinateSystem;
  result["CubeCamera.instance.type"] = cube.type;
  result["CubeCamera.instance.renderTarget"] = cube.renderTarget.width;
  result["CubeCamera.instance.activeMipmapLevel"] = cube.activeMipmapLevel;

  const capture: any = cube;
  const targetLog: any[] = [];
  const world = new THREE.Scene();
  const previous = new THREE.WebGLCubeRenderTarget(4);
  const xrState = { enabled: true };
  const captureRenderer = {
    coordinateSystem: THREE.WebGLCoordinateSystem,
    xr: xrState,
    getRenderTarget: () => previous,
    getActiveCubeFace: () => 3,
    getActiveMipmapLevel: () => 2,
    setRenderTarget: (target: any, face: number, mip: number) => {
      targetLog.push([target === previous, target === cube.renderTarget, face, mip]);
    },
    render: (scene: any, camera: any) => {
      targetLog.push([
        scene === world,
        faces.indexOf(camera),
        camera.up.y,
        xrState.enabled,
        capture.renderTarget.texture.generateMipmaps
      ]);
    }
  };
  capture.activeMipmapLevel = 1;
  capture.renderTarget.texture.generateMipmaps = true;
  capture.update(captureRenderer, world);
  result["CubeCamera.prototype.update"] = [
    targetLog,
    xrState.enabled,
    capture.coordinateSystem,
    capture.renderTarget.texture.pmremVersion
  ];

  const baseCam = new THREE.Camera();
  baseCam.position.set(1, 2, 3);
  baseCam.updateMatrixWorld();
  baseCam.add(new THREE.Group());
  const independent = baseCam.clone();
  const dst = new THREE.Camera();
  result["Camera.prototype.copy"] = [
    dst.copy(baseCam, false) === dst,
    dst.children.length,
    dst.matrixWorldInverse.toArray(),
    dst.projectionMatrix !== baseCam.projectionMatrix
  ];
  baseCam.position.x = 8;
  baseCam.matrixWorldInverse.identity();
  result["Camera.prototype.clone"] = [
    independent.position.toArray(),
    independent.matrixWorldInverse.toArray(),
    independent.children.length,
    independent.children[0] !== baseCam.children[0]
  ];
  const lens = new THREE.PerspectiveCamera(47, 1.25, 0.5, 40);
  lens.setViewOffset(400, 200, 20, 30, 100, 80);
  lens.filmOffset = 4;
  const lensCopy = new THREE.PerspectiveCamera();
  lensCopy.copy(lens);
  lens.clearViewOffset();
  result["PerspectiveCamera.prototype.copy"] = [
    lensCopy.fov,
    lensCopy.aspect,
    lensCopy.filmOffset,
    lensCopy.near,
    lensCopy.far,
    lensCopy.view !== lens.view,
    lensCopy.view?.enabled
  ];
  const orthoSource = new THREE.OrthographicCamera(-4, 2, 7, -3, 1, 99);
  orthoSource.zoom = 2;
  orthoSource.setViewOffset(50, 70, 2, 4, 30, 20);
  const orthoCopy = new THREE.OrthographicCamera();
  orthoCopy.copy(orthoSource);
  orthoSource.clearViewOffset();
  result["OrthographicCamera.prototype.copy"] = [
    orthoCopy.left,
    orthoCopy.right,
    orthoCopy.top,
    orthoCopy.bottom,
    orthoCopy.zoom,
    orthoCopy.view !== orthoSource.view,
    orthoCopy.view?.enabled
  ];
  const state: any = controls;
  result["Controls.prototype.update"] = [
    state.update(0.125) === undefined,
    state.state
  ];
  result["Controls.prototype.disconnect"] = [
    state.disconnect() === undefined,
    state.domElement === surface
  ];
  result["Controls.prototype.dispose"] = [
    state.dispose() === undefined,
    state.object === camera,
    state.enabled
  ];
  result["Controls.prototype.connect"] = controls.domElement === surface;
  result["Controls.instance.domElement"] = controls.domElement.width;
  result["Controls.instance.object"] = controls.object === camera;
  result["Controls.instance.enabled"] = state.enabled;
  result["Controls.instance.state"] = state.state;
  state.keys.UP = "ArrowUp";
  const sibling: any = new THREE.Controls(right);
  result["Controls.instance.keys"] = [state.keys.UP, Object.keys(sibling.keys).length];
  state.mouseButtons.LEFT = 2;
  result["Controls.instance.mouseButtons"] = [
    state.mouseButtons.LEFT,
    sibling.mouseButtons.LEFT,
    state.mouseButtons.MIDDLE,
    state.mouseButtons.RIGHT
  ];
  state.touches.TWO = 3;
  result["Controls.instance.touches"] = [
    state.touches.ONE,
    state.touches.TWO,
    sibling.touches.TWO
  ];
  const xr: any = controller;
  const hand = xr.getHandSpace();
  result["WebXRController.prototype.getHandSpace"] = [
    hand === xr.getHandSpace(),
    hand.inputState.pinching,
    hand.visible
  ];
  result["WebXRController.prototype.getTargetRaySpace"] = [
    ray === xr.getTargetRaySpace(),
    xr.getTargetRaySpace().linearVelocity.toArray()
  ];
  result["WebXRController.prototype.getGripSpace"] = [
    grip === xr.getGripSpace(),
    xr.getGripSpace().hasAngularVelocity
  ];
  const events: string[] = [];
  hand.addEventListener("connected", (event: any) => {
    events.push(event.data.handedness);
  });
  hand.addEventListener("select", (event: any) => {
    events.push(event.type);
  });
  hand.addEventListener("disconnected", () => {
    if (grip.visible) {
      events.push("grip still visible");
    }
  });
  result["WebXRController.prototype.connect"] = [
    xr.connect(source) === xr,
    connected,
    events.length
  ];
  result["WebXRController.prototype.dispatchEvent"] = [
    xr.dispatchEvent({ type: "select" }) === xr,
    events.slice()
  ];
  grip.visible = true;
  hand.visible = true;
  result["WebXRController.prototype.disconnect"] = [
    xr.disconnect(source) === xr,
    events,
    grip.visible,
    hand.visible
  ];

  result["LOD.prototype.addLevel"] = [
    lod.addLevel(low, -20, 0.1) === lod,
    low.parent === lod
  ];
  result["LOD.instance.levels"] = [
    lod.levels[0].distance,
    lod.levels[1].distance,
    lod.levels[1].hysteresis
  ];
  result["LOD.instance.autoUpdate"] = lod.autoUpdate;
  result["LOD.instance.isLOD"] = lod.isLOD;
  result["LOD.instance.type"] = lod.type;
  const eye = new THREE.PerspectiveCamera();
  eye.zoom = 2;
  lod.position.z = 5;
  lod.updateMatrixWorld();
  const selected: number[] = [];
  const visibility: boolean[] = [];
  for (const z of [35, 43, 45, 43, 41, 40]) {
    eye.position.z = z;
    eye.updateMatrixWorld();
    lod.update(eye);
    selected.push(lod.getCurrentLevel());
    visibility.push(high.visible, low.visible);
  }
  result["LOD.prototype.getCurrentLevel"] = selected;
  result["LOD.prototype.update"] = visibility;
  result["LOD.prototype.getObjectForDistance"] = [
    lod.getObjectForDistance(19) === high,
    lod.getObjectForDistance(20) === low
  ];
  result["LOD.prototype.removeLevel"] = [
    lod.removeLevel(-20),
    lod.removeLevel(20),
    lod.removeLevel(20),
    low.parent === null
  ];
  result["RectAreaLight.instance.width"] = [other.width, light.width];
  result["RectAreaLight.instance.height"] = light.height;
  result["RectAreaLight.instance.type"] = light.type;
  result["RectAreaLight.instance.isRectAreaLight"] = light.isRectAreaLight;
  const power = light.power;
  light.power = 240 * Math.PI;
  light.height = 10;
  result["RectAreaLight.prototype.power"] = [
    power,
    light.intensity,
    light.power,
    other.power
  ];
  result["LightProbe.instance.isLightProbe"] = probe.isLightProbe;
  result["LightProbe.instance.sh"] = probe.sh.toArray();
  values[8] = 12;
  result["LightProbe.prototype.fromJSON"] = [
    probe.fromJSON({ sh: values, intensity: 0.75 }) === probe,
    probe.sh.coefficients[2].z,
    probe.intensity
  ];
  // Fix UUIDs so the entire serialized record can be compared on both runtimes.
  function record(obj: any, id: string) {
    obj.uuid = id;
    return obj.toJSON();
  }
  const branch: any = new THREE.Object3D();
  branch.name = "branch";
  branch.layers.set(3);
  branch.position.set(3, 2, 1);
  branch.updateMatrix();
  branch.userData = { id: 23 };
  const leaf: any = new THREE.Group();
  leaf.uuid = "leaf";
  leaf.visible = false;
  leaf.castShadow = true;
  leaf.matrixAutoUpdate = false;
  branch.add(leaf);
  result["Object3D.prototype.toJSON"] = record(branch, "parent");
  const stage: any = new THREE.Scene();
  stage.background = new THREE.Color(0x115599);
  stage.backgroundIntensity = 0.25;
  stage.environmentIntensity = 2;
  stage.backgroundRotation.y = 0.3;
  stage.add(branch);
  result["Scene.prototype.toJSON"] = record(stage, "stage");
  const wide: any = new THREE.PerspectiveCamera(60, 1.5, 0.5, 120);
  wide.setViewOffset(900, 600, 300, 0, 300, 600);
  wide.filmOffset = 1;
  const parallel: any = new THREE.OrthographicCamera(-2, 4, 3, -1, 1, 300);
  parallel.zoom = 2;
  result["PerspectiveCamera.prototype.toJSON"] = record(wide, "wide");
  result["OrthographicCamera.prototype.toJSON"] = record(parallel, "parallel");
  const lamp: any = new THREE.SpotLight("#88ff00", 3, 12, 0.5, 0.25, 1);
  lamp.shadow.camera.uuid = "shadow";
  lamp.target.uuid = "target";
  lamp.shadow.mapSize.set(128, 256);
  lamp.shadow.bias = 0.02;
  result["Light.prototype.toJSON"] = [
    record(new THREE.Light("#775533", 2), "light"),
    record(lamp, "spot")
  ];
  result["RectAreaLight.prototype.toJSON"] = record(
    new THREE.RectAreaLight("#00ff33", 4, 8, 2),
    "panel"
  );
  result["LightProbe.prototype.toJSON"] = record(probe, "probe");
  const detail: any = new THREE.LOD(),
    detailed: any = new THREE.Object3D(),
    coarse: any = new THREE.Object3D();
  detailed.uuid = "fine";
  coarse.uuid = "coarse";
  coarse.name = "distant";
  detail.addLevel(coarse, 10, 0.1);
  detail.addLevel(detailed, 0);
  detail.autoUpdate = false;
  detail.position.set(2, 0, 0);
  detail.updateMatrixWorld(true);
  result["LOD.prototype.toJSON"] = record(detail, "detail");
  const duplicateLOD: any = new THREE.LOD();
  result["LOD.prototype.copy"] = [
    duplicateLOD.copy(detail) === duplicateLOD,
    duplicateLOD.autoUpdate,
    duplicateLOD.children.length,
    duplicateLOD.levels[1].object !== coarse,
    duplicateLOD.levels[1].object.name,
    duplicateLOD.levels[1].distance,
    duplicateLOD.levels[1].hysteresis
  ];
  const hits: string[] = [];
  detailed.raycast = (_r: any, h: string[]) => h.push("fine");
  coarse.raycast = (_r: any, h: string[]) => h.push("coarse");
  const picker = new THREE.Raycaster();
  picker.ray.origin.set(10, 0, 0);
  detail.raycast(picker, hits);
  picker.ray.origin.set(14, 0, 0);
  detail.raycast(picker, hits);
  result["LOD.prototype.raycast"] = hits;
  return result;
}
