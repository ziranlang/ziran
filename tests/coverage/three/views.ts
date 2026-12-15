import { THREE } from "./reference.ts";

export function views() {
  const result: any = {};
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
  return result;
}
