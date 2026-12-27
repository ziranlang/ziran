import { THREE } from "./reference.ts";

export function nodes() {
  const result: any = {};
  const geo = new THREE.BufferGeometry().setFromPoints([
    new THREE.Vector3(0, 0, 0),
    new THREE.Vector3(3, 4, 0),
    new THREE.Vector3(3, 4, 2),
    new THREE.Vector3(3, 4, 8)
  ]);
  const line = new THREE.Line(geo);
  line.computeLineDistances();
  result.Line = [
    geo.getAttribute("lineDistance").getX(1),
    geo.getAttribute("lineDistance").getX(3)
  ];
  const loop = new THREE.LineLoop(geo);
  loop.position.set(1, 2, 3);
  const loopCopy = loop.clone();
  loop.position.setScalar(0);
  loopCopy.computeLineDistances();
  result.LineLoop = [
    loopCopy.position.toArray(),
    loopCopy.geometry === geo,
    geo.getAttribute("lineDistance").getX(2)
  ];
  const pairs = new THREE.LineSegments(geo);
  pairs.computeLineDistances();
  result.LineSegments = [
    geo.getAttribute("lineDistance").getX(2),
    geo.getAttribute("lineDistance").getX(3)
  ];
  const points = new THREE.Points(geo);
  points.scale.setScalar(2);
  const dots = points.clone();
  points.scale.setScalar(1);
  result.Points = [
    dots.geometry === geo,
    dots.material === points.material,
    dots.scale.toArray()
  ];
  const sprite = new THREE.Sprite();
  sprite.center.set(0.2, 0.75);
  const copy = sprite.clone();
  sprite.center.set(0, 0);
  result.Sprite = [copy.center.toArray(), copy.material === sprite.material];
  const mat = new THREE.MeshBasicMaterial();
  const mesh = new THREE.InstancedMesh(geo, mat, 2);
  const m = new THREE.Matrix4().makeTranslation(1, 2, 3);
  mesh.setMatrixAt(1, m);
  m.identity();
  mesh.getMatrixAt(1, m);
  const ink = new THREE.Color(0xff0000);
  mesh.setColorAt(1, ink);
  ink.set(0);
  mesh.getColorAt(1, ink);
  result.InstancedMesh = [
    m.elements[13],
    m.elements[14],
    ink.getHexString(),
    mesh.count
  ];
  const batch = new THREE.BatchedMesh(3, 16, 24, mat);
  const part = batch.addGeometry(geo);
  const id = batch.addInstance(part);
  batch.setVisibleAt(id, false);
  batch.setMatrixAt(id, m);
  m.identity();
  batch.getMatrixAt(id, m);
  result.BatchedMesh = [
    batch.instanceCount,
    batch.getGeometryIdAt(id),
    batch.getVisibleAt(id),
    m.elements[12],
    batch.unusedVertexCount
  ];
  const weights = new THREE.Float32BufferAttribute([2, 1, 1, 0, 0, 0, 0, 0], 4);
  const skin = new THREE.SkinnedMesh(
    new THREE.BufferGeometry().setAttribute("skinWeight", weights),
    mat
  );
  skin.normalizeSkinWeights();
  result.SkinnedMesh = [
    weights.getX(0),
    weights.getY(0),
    weights.getX(1),
    weights.getW(1)
  ];
  const bone = new THREE.Bone();
  const child = new THREE.Bone();
  child.name = "tip";
  bone.add(child);
  const rig = new THREE.Skeleton([bone, child]);
  const shared = rig.clone();
  child.position.set(0, 3, 0);
  bone.updateMatrixWorld(true);
  rig.update();
  result.Skeleton = [
    rig.boneMatrices[29],
    rig.getBoneByName("tip") === child,
    shared.bones === rig.bones,
    shared.bones[0] === bone,
    rig.boneInverses[1].elements[15]
  ];
  const guide = new THREE.SkeletonHelper(bone);
  guide.updateMatrixWorld(true);
  result.SkeletonHelper = [
    guide.geometry.getAttribute("position").getY(0),
    guide.bones.length,
    guide.geometry.getAttribute("position").count,
    guide.bones[1] === child
  ];
  const axes = new THREE.AxesHelper(3);
  axes.setColors(0x00ff00, 0xff0000, 0x0000ff);
  result.AxesHelper = [
    axes.geometry.getAttribute("position").getZ(5),
    axes.geometry.getAttribute("color").getY(1),
    axes.geometry.getAttribute("color").getX(2)
  ];
  const grid = new THREE.GridHelper(8, 4);
  const path = grid.geometry.getAttribute("position");
  result.GridHelper = [path.count, path.getX(0), path.getZ(4), path.getZ(19)];
  const polar = new THREE.PolarGridHelper(8, 4, 2, 8);
  const radial = polar.geometry.getAttribute("position");
  result.PolarGridHelper = [
    radial.count,
    radial.getZ(1),
    radial.getX(3),
    radial.getZ(24)
  ];
  const arrow = new THREE.ArrowHelper(
    new THREE.Vector3(0, 1, 0),
    new THREE.Vector3(1, 2, 3)
  );
  arrow.setLength(6, 2, 1);
  result.ArrowHelper = [
    arrow.position.toArray(),
    arrow.line.scale.y,
    arrow.cone.scale.toArray(),
    arrow.cone.position.y
  ];
  const bounds = new THREE.Box3Helper(
    new THREE.Box3(new THREE.Vector3(-1, -2, -3), new THREE.Vector3(3, 6, 9))
  );
  bounds.updateMatrixWorld(true);
  result.Box3Helper = [bounds.position.toArray(), bounds.scale.toArray()];
  const box = new THREE.BoxHelper(points);
  points.position.set(1, 2, 3);
  box.update();
  const corners = box.geometry.getAttribute("position");
  result.BoxHelper = [corners.getX(0), corners.getY(1), corners.getZ(7)];
  const plane = new THREE.PlaneHelper(
    new THREE.Plane(new THREE.Vector3(0, 0, 1), -4),
    6
  );
  plane.updateMatrixWorld(true);
  result.PlaneHelper = [plane.position.z, plane.scale.toArray()];
  const camera = new THREE.OrthographicCamera(-2, 2, 2, -2, 1, 10);
  const view = new THREE.CameraHelper(camera);
  camera.zoom = 2;
  camera.updateProjectionMatrix();
  view.update();
  const lines = view.geometry.getAttribute("position");
  result.CameraHelper = [lines.getX(0), lines.getY(1), lines.getZ(0), lines.getZ(8)];
  const light = new THREE.DirectionalLight();
  const direction = new THREE.DirectionalLightHelper(light, 2);
  light.position.set(3, 0, 4);
  direction.update();
  result.DirectionalLightHelper = [
    direction.targetLine.scale.z,
    direction.light === light
  ];
  const sky = new THREE.HemisphereLight("#ffffff", "#223355", 2);
  const dome = new THREE.HemisphereLightHelper(sky, 2, 0x00ff00);
  dome.color = 0xff0000;
  dome.update();
  result.HemisphereLightHelper = [
    dome.material.color.getHexString(),
    dome.light === sky
  ];
  const bulb = new THREE.PointLight("#fff", 1, 4);
  const reach = new THREE.PointLightHelper(bulb, 1);
  reach.color = 0x3344ff;
  reach.update();
  const blue = reach.material.color.getHexString();
  reach.color = 0xffcc00;
  reach.update();
  result.PointLightHelper = [blue, reach.material.color.getHexString()];
  const spot = new THREE.SpotLight("#fff", 1, 5, 0.5);
  const beam = new THREE.SpotLightHelper(spot);
  spot.distance = 8;
  beam.update();
  result.SpotLightHelper = [beam.cone.scale.z, Math.round(beam.cone.scale.x * 1000)];
  result["SkinnedMesh.prototype.normalizeSkinWeights"] = [
    weights.getZ(0),
    weights.getX(1),
    weights.getY(1)
  ];
  result["SkinnedMesh.instance.type"] = skin.type;
  result["SkinnedMesh.instance.isSkinnedMesh"] = skin.isSkinnedMesh;
  result["Skeleton.instance.bones"] = [rig.bones.length, rig.bones[1] === child];
  result["Skeleton.instance.uuid"] = [rig.uuid.length, rig.uuid !== shared.uuid];
  result["Skeleton.prototype.getBoneByName"] = [
    rig.getBoneByName("tip") === child,
    rig.getBoneByName("missing") === undefined
  ];
  result["Skeleton.prototype.clone"] = [
    shared.bones !== rig.bones,
    shared.bones[0] === bone,
    shared.boneInverses === rig.boneInverses,
    shared.boneMatrices !== rig.boneMatrices
  ];
  result["Skeleton.instance.boneMatrices"] = [
    rig.boneMatrices.length,
    rig.boneMatrices[29]
  ];
  const initialMatrices = shared.boneMatrices;
  shared.init();
  result["Skeleton.prototype.init"] = [
    initialMatrices !== shared.boneMatrices,
    shared.boneMatrices.length,
    shared.boneMatrices[29]
  ];
  rig.calculateInverses();
  result["Skeleton.prototype.calculateInverses"] = [
    rig.boneInverses.length,
    rig.boneInverses[1].elements[13]
  ];
  result["Skeleton.instance.boneInverses"] = rig.boneInverses[1].elements
    .slice(12, 16)
    .map((v: number) => v + 0);
  const serial: any = rig.toJSON();
  serial.boneInverses[1][13] = 500;
  result["Skeleton.prototype.toJSON"] = [
    serial.metadata,
    serial.uuid === rig.uuid,
    serial.bones[0] === bone.uuid,
    serial.bones[1] === child.uuid,
    rig.boneInverses[1].elements[13]
  ];
  const jointIndices = new THREE.Uint16BufferAttribute([0, 1, 1, 0, 1, 0, 0, 0], 4);
  skin.geometry.setAttribute("skinIndex", jointIndices);
  skin.geometry.setAttribute(
    "position",
    new THREE.Float32BufferAttribute([1, 0, 0, 1, 4, 0], 3)
  );
  skin.position.x = 2;
  skin.bind(rig);
  result["SkinnedMesh.prototype.bind"] = [
    skin.skeleton === rig,
    skin.bindMatrix.elements[12],
    skin.bindMatrixInverse.elements[12]
  ];
  result["SkinnedMesh.instance.bindMatrix"] = skin.bindMatrix.elements[12];
  result["SkinnedMesh.instance.bindMode"] = skin.bindMode;
  child.position.y += 4;
  bone.position.x = 3;
  bone.updateMatrixWorld(true);
  rig.update();
  result["Skeleton.prototype.update"] = [
    rig.boneMatrices[12],
    rig.boneMatrices[28],
    rig.boneMatrices[29]
  ];
  const vertex = new THREE.Vector3(10, 0, 3);
  result["SkinnedMesh.prototype.applyBoneTransform"] = [
    skin.applyBoneTransform(0, vertex) === vertex,
    vertex.toArray()
  ];
  result["SkinnedMesh.prototype.getVertexPosition"] = [
    skin.getVertexPosition(0, vertex).toArray(),
    skin.getVertexPosition(1, vertex).toArray()
  ];
  skin.position.x = 6;
  skin.updateMatrixWorld(true);
  result["SkinnedMesh.instance.bindMatrixInverse"] =
    skin.bindMatrixInverse.elements[12];
  const attached = skin.getVertexPosition(0, vertex).toArray();
  skin.bindMode = THREE.DetachedBindMode;
  skin.updateMatrixWorld(true);
  result["SkinnedMesh.prototype.updateMatrixWorld"] = [
    attached,
    skin.getVertexPosition(0, vertex).toArray(),
    skin.matrixWorld.elements[12],
    skin.bindMatrixInverse.elements[12]
  ];
  skin.computeBoundingBox();
  skin.computeBoundingSphere();
  const boxBefore = skin.boundingBox,
    sphereBefore = skin.boundingSphere;
  result["SkinnedMesh.instance.boundingBox"] = [
    boxBefore?.min.toArray(),
    boxBefore?.max.toArray()
  ];
  result["SkinnedMesh.instance.boundingSphere"] = [
    sphereBefore?.center.toArray(),
    sphereBefore?.radius
  ];
  child.position.y -= 2;
  bone.updateMatrixWorld(true);
  skin.computeBoundingBox();
  skin.computeBoundingSphere();
  result["SkinnedMesh.prototype.computeBoundingBox"] = [
    skin.boundingBox === boxBefore,
    skin.boundingBox?.max.toArray()
  ];
  result["SkinnedMesh.prototype.computeBoundingSphere"] = [
    skin.boundingSphere === sphereBefore,
    skin.boundingSphere?.center.toArray(),
    skin.boundingSphere?.radius
  ];
  const packed = rig.computeBoneTexture();
  const tex: any = rig.boneTexture;
  result["Skeleton.prototype.computeBoneTexture"] = [
    packed === rig,
    tex.image.width,
    tex.image.height,
    tex.image.data === rig.boneMatrices,
    tex.image.data.length,
    tex.image.data[29],
    tex.type,
    tex.format,
    tex.version
  ];
  rig.update();
  result["Skeleton.instance.boneTexture"] = [
    tex.image.data[29],
    tex.version,
    tex.image.data[63]
  ];
  let releases = 0;
  tex.addEventListener("dispose", () => {
    releases++;
  });
  rig.dispose();
  rig.dispose();
  result["Skeleton.prototype.dispose"] = [releases, rig.boneTexture === null];
  skin.pose();
  result["SkinnedMesh.prototype.pose"] = [
    bone.position.x,
    child.position.y,
    skin.getVertexPosition(1, vertex).toArray()
  ];
  bone.position.set(7, 8, 9);
  bone.rotation.z = 0.5;
  child.scale.set(-2, 3, 4);
  child.rotation.x = -0.25;
  bone.updateMatrixWorld(true);
  const reordered = new THREE.Skeleton([child, bone]);
  bone.position.setScalar(0);
  child.scale.setScalar(1);
  bone.rotation.z = 0;
  child.rotation.x = 0;
  bone.updateMatrixWorld(true);
  reordered.pose();
  result["Skeleton.prototype.pose"] = [
    Math.round(bone.position.x * 1000),
    Math.round(bone.rotation.z * 1000),
    Math.round(child.position.y * 1000),
    Math.round(child.scale.x * 1000),
    Math.round(child.rotation.x * 1000)
  ];
  return result;
}
