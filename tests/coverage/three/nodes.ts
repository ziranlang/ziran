import { THREE } from "./reference.ts";

export function nodes() {
  const result: any = {};
  const pickGeometry = new THREE.BufferGeometry()
    .setFromPoints([
      new THREE.Vector3(-2, 0, 0),
      new THREE.Vector3(2, 0, 0),
      new THREE.Vector3(0, 2, 0),
      new THREE.Vector3(0, 0, -4)
    ])
    .setIndex([3, 0, 1, 2]);
  pickGeometry.setDrawRange(1, 3);
  const pickRay = new THREE.Raycaster(
    new THREE.Vector3(1, 0.25, 5),
    new THREE.Vector3(0, 0, -1),
    0,
    6
  );
  const pickLine = new THREE.Line(pickGeometry);
  pickLine.position.x = 1;
  pickLine.updateMatrixWorld(true);
  pickRay.params.Line.threshold = 0.25;
  const lineHits: any[] = [];
  pickLine.raycast(pickRay, lineHits);
  pickRay.far = 4;
  const clippedHits = pickRay.intersectObject(pickLine, false);
  pickRay.far = 6;
  const loopPick = new THREE.LineLoop(pickGeometry);
  pickRay.ray.origin.set(-1, 1, 5);
  const loopHits = pickRay.intersectObject(loopPick, false);
  result["Line.prototype.raycast"] = [
    lineHits.length,
    lineHits[0].point.toArray(),
    lineHits[0].distance,
    lineHits[0].index,
    lineHits[0].object === pickLine,
    clippedHits.length,
    loopHits.length,
    loopHits[0].index,
    loopHits[0].point.toArray()
  ];
  const pickPoints = new THREE.Points(pickGeometry);
  pickPoints.scale.setScalar(2);
  pickPoints.updateMatrixWorld(true);
  pickRay.ray.origin.set(4, 0.5, 5);
  pickRay.params.Points.threshold = 0.5;
  const edgeHits = pickRay.intersectObject(pickPoints, false);
  pickRay.params.Points.threshold = 0.6;
  const pointHits: any[] = [];
  pickPoints.raycast(pickRay, pointHits);
  result["Points.prototype.raycast"] = [
    edgeHits.length,
    pointHits.length,
    pointHits[0].point.toArray(),
    pointHits[0].distance,
    pointHits[0].distanceToRay,
    pointHits[0].index,
    pointHits[0].object === pickPoints,
    pickRay.ray.origin.toArray()
  ];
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
  const segment = new THREE.BufferGeometry().setFromPoints([
    new THREE.Vector3(-1, 0, 0),
    new THREE.Vector3(1, 0, 0)
  ]);
  const placed = new THREE.InstancedMesh(segment, mat, 2);
  const noBox = placed.boundingBox === null,
    noBall = placed.boundingSphere === null;
  placed.setMatrixAt(0, new THREE.Matrix4().makeScale(2, 1, 1));
  placed.setMatrixAt(1, new THREE.Matrix4().makeTranslation(8, 0, 0));
  placed.setColorAt(1, new THREE.Color(0x123456));
  placed.computeBoundingBox();
  placed.computeBoundingSphere();
  const extent = placed.boundingBox,
    ball = placed.boundingSphere;
  result["InstancedMesh.instance.boundingBox"] = [
    noBox,
    extent?.min.toArray(),
    extent?.max.toArray()
  ];
  result["InstancedMesh.instance.boundingSphere"] = [
    noBall,
    ball?.center.toArray(),
    ball?.radius
  ];
  const placedCopy = new THREE.InstancedMesh(segment, mat, 1);
  const copiedInstances = placedCopy.copy(placed) === placedCopy;
  placed.count = 1;
  placed.setMatrixAt(1, new THREE.Matrix4());
  placed.setColorAt(1, new THREE.Color(0xffffff));
  placed.computeBoundingBox();
  placed.computeBoundingSphere();
  result["InstancedMesh.prototype.computeBoundingBox"] = [
    placed.boundingBox === extent,
    extent?.min.toArray(),
    extent?.max.toArray()
  ];
  result["InstancedMesh.prototype.computeBoundingSphere"] = [
    placed.boundingSphere === ball,
    ball?.center.toArray(),
    ball?.radius
  ];
  const savedMatrix = new THREE.Matrix4(),
    savedColor = new THREE.Color();
  placedCopy.getMatrixAt(1, savedMatrix);
  placedCopy.getColorAt(1, savedColor);
  result["InstancedMesh.prototype.copy"] = [
    copiedInstances,
    placedCopy.count,
    placedCopy.geometry === segment,
    placedCopy.instanceMatrix !== placed.instanceMatrix,
    savedMatrix.elements[12],
    savedColor.getHex(),
    placedCopy.boundingBox?.max.toArray(),
    placedCopy.boundingSphere?.radius,
    placed.clone().count
  ];

  const submitted = new THREE.BufferGeometry()
    .setFromPoints([
      new THREE.Vector3(-2, 0, 0),
      new THREE.Vector3(2, 0, 0),
      new THREE.Vector3(0, 200, 0)
    ])
    .setIndex([1, 0, 1]);
  const crowd = new THREE.BatchedMesh(4, 20, 30, mat);
  const slot = crowd.addGeometry(submitted),
    left = crowd.addInstance(slot),
    right = crowd.addInstance(slot);
  submitted.getAttribute("position").setX(0, -47);
  const partBox = new THREE.Box3(),
    partBall = new THREE.Sphere();
  result["BatchedMesh.prototype.getBoundingBoxAt"] = [
    crowd.getBoundingBoxAt(slot, partBox) === partBox,
    partBox.min.toArray(),
    partBox.max.toArray(),
    crowd.getBoundingBoxAt(99, partBox) === null
  ];
  result["BatchedMesh.prototype.getBoundingSphereAt"] = [
    crowd.getBoundingSphereAt(slot, partBall) === partBall,
    partBall.center.toArray(),
    partBall.radius,
    crowd.getBoundingSphereAt(99, partBall) === null
  ];
  partBox.makeEmpty();
  partBall.makeEmpty();
  const initialBox = crowd.boundingBox === null,
    initialBall = crowd.boundingSphere === null;
  crowd.setMatrixAt(left, new THREE.Matrix4().makeScale(3, 1, 1));
  crowd.setMatrixAt(right, new THREE.Matrix4().makeTranslation(12, 0, 0));
  crowd.setVisibleAt(right, false);
  crowd.computeBoundingBox();
  crowd.computeBoundingSphere();
  const unionBox = crowd.boundingBox,
    unionBall = crowd.boundingSphere;
  result["BatchedMesh.instance.boundingBox"] = [
    initialBox,
    unionBox?.min.toArray(),
    unionBox?.max.toArray()
  ];
  result["BatchedMesh.instance.boundingSphere"] = [
    initialBall,
    unionBall?.center.toArray(),
    unionBall?.radius
  ];
  crowd.deleteInstance(left);
  submitted.getAttribute("position").setX(0, 0);
  crowd.setGeometryAt(slot, submitted);
  crowd.computeBoundingBox();
  crowd.computeBoundingSphere();
  result["BatchedMesh.prototype.computeBoundingBox"] = [
    crowd.boundingBox === unionBox,
    unionBox?.min.toArray(),
    unionBox?.max.toArray()
  ];
  result["BatchedMesh.prototype.computeBoundingSphere"] = [
    crowd.boundingSphere === unionBall,
    unionBall?.center.toArray(),
    unionBall?.radius
  ];

  const items = new THREE.InstancedMesh(geo, mat, 3);
  const transforms = items.instanceMatrix;
  result["InstancedMesh.instance.isInstancedMesh"] = items.isInstancedMesh;
  result["InstancedMesh.instance.instanceMatrix"] = [
    transforms.isInstancedBufferAttribute,
    transforms.itemSize,
    transforms.count,
    transforms.array[0],
    transforms.array[21],
    transforms.array[47]
  ];
  const move = new THREE.Matrix4().makeTranslation(1 / 7, -3, 9);
  items.setMatrixAt(2, move);
  move.identity();
  result["InstancedMesh.prototype.setMatrixAt"] = [
    transforms.array[44],
    transforms.array[45],
    transforms.array[46],
    move.elements[14]
  ];
  transforms.array[45] = -17;
  items.getMatrixAt(2, move);
  result["InstancedMesh.prototype.getMatrixAt"] = move.elements.slice();
  const blank = items.instanceColor === null;
  items.count = 2;
  const tint = new THREE.Color(0.25, 0.125, 1 / 3);
  items.setColorAt(1, tint);
  const colors = items.instanceColor!;
  result["InstancedMesh.instance.count"] = [
    items.count,
    transforms.count,
    colors.count
  ];
  result["InstancedMesh.instance.instanceColor"] = [
    blank,
    colors.isInstancedBufferAttribute,
    colors.itemSize,
    colors.array[0],
    colors.array[8]
  ];
  tint.set(0);
  result["InstancedMesh.prototype.setColorAt"] = [
    colors.array[3],
    colors.array[4],
    colors.array[5]
  ];
  colors.array[3] = 0.75;
  items.getColorAt(1, tint);
  result["InstancedMesh.prototype.getColorAt"] = [tint.r, tint.g, tint.b];
  const morph: any = { morphTargetInfluences: [0.25, 0.125] };
  const beforeMorph = items.morphTexture === null;
  items.setMorphAt(1, morph);
  const texture: any = items.morphTexture!;
  result["InstancedMesh.instance.morphTexture"] = [
    beforeMorph,
    texture.image.width,
    texture.image.height,
    texture.type,
    texture.format
  ];
  const relative: any = items.geometry;
  relative.morphTargetsRelative = true;
  items.setMorphAt(0, morph);
  relative.morphTargetsRelative = false;
  const image = texture.image.data;
  result["InstancedMesh.prototype.setMorphAt"] = [
    image[0],
    image[1],
    image[2],
    image[3],
    image[4],
    image[5]
  ];
  morph.morphTargetInfluences = [0, 0];
  items.getMorphAt(1, morph);
  result["InstancedMesh.prototype.getMorphAt"] = morph.morphTargetInfluences;
  const morphItems: any = items;
  result["InstancedMesh.prototype.updateMorphTargets"] = [
    morphItems.updateMorphTargets() === undefined,
    morphItems.morphTexture === texture,
    morphItems.morphTargetInfluences === undefined,
    morphItems.morphTexture.image.data[4]
  ];
  let textureEvents = 0,
    instanceEvents = 0;
  items.addEventListener("dispose", () => {
    instanceEvents++;
  });
  texture.addEventListener("dispose", () => {
    textureEvents++;
  });
  items.dispose();
  items.dispose();
  result["InstancedMesh.prototype.dispose"] = [
    textureEvents,
    instanceEvents,
    items.morphTexture === null
  ];

  const tile = new THREE.BufferGeometry()
    .setFromPoints([
      new THREE.Vector3(0, 0, 0),
      new THREE.Vector3(2, 0, 0),
      new THREE.Vector3(0, 2, 0)
    ])
    .setIndex([0, 1, 2]);
  const faceGeo = tile.clone();
  faceGeo.setAttribute("uv", new THREE.Float32BufferAttribute([0, 0, 1, 0, 0, 1], 2));
  faceGeo.setAttribute(
    "normal",
    new THREE.Float32BufferAttribute([0, 0, 1, 1, 0, 0, 0, 1, 0], 3)
  );
  const picker = new THREE.Raycaster(
    new THREE.Vector3(0.5, 0.5, 5),
    new THREE.Vector3(0, 0, -1),
    0,
    8
  );
  function triangleHits(obj: any) {
    const hits: any[] = [];
    obj.raycast(picker, hits);
    return hits.map((hit: any) => [
      hit.object === obj,
      hit.point.toArray(),
      hit.distance,
      hit.faceIndex,
      hit.face.a,
      hit.face.b,
      hit.face.c,
      hit.face.normal.toArray(),
      hit.face.materialIndex,
      hit.barycoord.toArray(),
      hit.uv.toArray(),
      hit.normal.toArray(),
      hit.instanceId ?? -1,
      hit.batchId ?? -1
    ]);
  }
  const surf = new THREE.MeshBasicMaterial();
  const panelPick = new THREE.Mesh(faceGeo, surf);
  panelPick.position.z = 1;
  panelPick.updateMatrixWorld(true);
  const frontHits = triangleHits(panelPick);
  picker.ray.origin.z = -3;
  picker.ray.direction.z = 1;
  const reverseMiss = triangleHits(panelPick);
  surf.side = THREE.BackSide;
  const reverseHits = triangleHits(panelPick);
  picker.ray.origin.z = 5;
  picker.ray.direction.z = -1;
  surf.side = THREE.FrontSide;
  faceGeo.setDrawRange(0, 0);
  const clippedFaces = triangleHits(panelPick);
  faceGeo.setDrawRange(0, 3);
  result["Mesh.prototype.raycast"] = [
    frontHits,
    reverseMiss,
    reverseHits,
    clippedFaces
  ];
  const cells = new THREE.InstancedMesh(faceGeo, surf, 3);
  cells.setMatrixAt(0, new THREE.Matrix4().makeTranslation(3, 0, 0));
  cells.setMatrixAt(1, new THREE.Matrix4().makeTranslation(0, 0, 2));
  cells.position.z = 1;
  cells.updateMatrixWorld(true);
  result["InstancedMesh.prototype.raycast"] = triangleHits(cells);
  const packedPick = new THREE.BatchedMesh(3, 10, 12, surf);
  const sliceA = packedPick.addGeometry(faceGeo),
    sliceB = packedPick.addGeometry(faceGeo);
  const hiddenPick = packedPick.addInstance(sliceA),
    shownPick = packedPick.addInstance(sliceB);
  packedPick.setVisibleAt(hiddenPick, false);
  packedPick.setMatrixAt(shownPick, new THREE.Matrix4().makeTranslation(0, 0, 2));
  result["BatchedMesh.prototype.raycast"] = triangleHits(packedPick);
  const posedGeo = faceGeo.clone();
  posedGeo.setAttribute(
    "skinIndex",
    new THREE.Uint16BufferAttribute([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0], 4)
  );
  posedGeo.setAttribute(
    "skinWeight",
    new THREE.Float32BufferAttribute([1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0], 4)
  );
  const posedMesh = new THREE.SkinnedMesh(posedGeo, surf),
    joint = new THREE.Bone();
  posedMesh.bind(new THREE.Skeleton([joint]));
  joint.position.z = 2;
  joint.updateMatrixWorld(true);
  const posedHits = triangleHits(posedMesh);
  picker.near = 4;
  result["SkinnedMesh.prototype.raycast"] = [posedHits, triangleHits(posedMesh)];
  const billboard = new THREE.Sprite(
    new THREE.SpriteMaterial({ sizeAttenuation: false })
  );
  billboard.center.set(0, 0);
  billboard.scale.set(0.5, 0.5, 1);
  billboard.updateMatrixWorld(true);
  const eye = new THREE.PerspectiveCamera();
  eye.position.z = 4;
  eye.updateMatrixWorld(true);
  picker.camera = eye;
  picker.near = 0;
  picker.ray.origin.set(0.5, 1.5, 4);
  const secondHalf: any[] = [];
  billboard.raycast(picker, secondHalf);
  picker.ray.origin.set(1.5, 0.5, 4);
  const firstHalf = picker.intersectObject(billboard, false);
  picker.ray.origin.x = 3;
  result["Sprite.prototype.raycast"] = [
    secondHalf[0].uv.toArray(),
    secondHalf[0].point.toArray(),
    secondHalf[0].object === billboard,
    firstHalf[0].uv?.toArray(),
    firstHalf[0].distance,
    picker.intersectObject(billboard, false).length
  ];
  const drawBatch: any = new THREE.BatchedMesh(5, 16, 24, surf);
  const drawGeo = drawBatch.addGeometry(faceGeo);
  for (let i = 0; i < 4; i++) {
    const slot = drawBatch.addInstance(drawGeo);
    drawBatch.setMatrixAt(
      slot,
      new THREE.Matrix4().makeTranslation(i === 2 ? 40 : 0, 0, -i)
    );
  }
  drawBatch.setVisibleAt(3, false);
  const passCamera = new THREE.OrthographicCamera(-3, 3, 3, -3, 0.1, 20);
  passCamera.position.z = 5;
  passCamera.updateMatrixWorld(true);
  const passLog: any[] = [];
  drawBatch.setCustomSort((list: any[], camera: any) => {
    passLog.push([
      camera === passCamera,
      list.map((item) => [item.index, item.start, item.count, item.z])
    ]);
    list.reverse();
  });
  drawBatch.onBeforeRender(null, null, passCamera, drawBatch.geometry, surf);
  drawBatch.perObjectFrustumCulled = false;
  drawBatch.onBeforeRender(null, null, passCamera, drawBatch.geometry, surf);
  result["BatchedMesh.prototype.onBeforeRender"] = passLog.slice();
  drawBatch.perObjectFrustumCulled = true;
  passCamera.position.x = 40;
  passCamera.updateMatrixWorld(true);
  drawBatch.onBeforeShadow(null, null, eye, passCamera, drawBatch.geometry, surf);
  result["BatchedMesh.prototype.onBeforeShadow"] = passLog[2];
  const pool: any = new THREE.BatchedMesh(4, 20, 30, mat);
  const first = pool.addGeometry(tile, 5, 6),
    second = pool.addGeometry(tile);
  result["BatchedMesh.prototype.addGeometry"] = [
    first,
    second,
    pool.getGeometryRangeAt(first)
  ];
  result["BatchedMesh.prototype.unusedVertexCount"] = pool.unusedVertexCount;
  result["BatchedMesh.prototype.unusedIndexCount"] = pool.unusedIndexCount;
  const range: any = {};
  result["BatchedMesh.prototype.getGeometryRangeAt"] = [
    pool.getGeometryRangeAt(second, range) === range,
    range
  ];
  const i0 = pool.addInstance(second),
    i1 = pool.addInstance(first);
  result["BatchedMesh.prototype.addInstance"] = [i0, i1, pool.getVisibleAt(i0)];
  result["BatchedMesh.prototype.instanceCount"] = pool.instanceCount;
  result["BatchedMesh.prototype.maxInstanceCount"] = pool.maxInstanceCount;
  result["BatchedMesh.instance.isBatchedMesh"] = pool.isBatchedMesh;
  result["BatchedMesh.prototype.setGeometryIdAt"] = [
    pool.getGeometryIdAt(i1),
    pool.setGeometryIdAt(i1, second) === pool
  ];
  result["BatchedMesh.prototype.getGeometryIdAt"] = [
    pool.getGeometryIdAt(i0),
    pool.getGeometryIdAt(i1)
  ];
  result["BatchedMesh.prototype.setVisibleAt"] = [
    pool.setVisibleAt(i0, false) === pool,
    pool.getVisibleAt(i0)
  ];
  result["BatchedMesh.prototype.getVisibleAt"] = [
    pool.getVisibleAt(i0),
    pool.getVisibleAt(i1)
  ];
  result["BatchedMesh.prototype.setColorAt"] = pool.setColorAt(i0, tint) === pool;
  tint.set(0);
  result["BatchedMesh.prototype.getColorAt"] = [
    pool.getColorAt(i0, tint) === tint,
    tint.r,
    tint.g,
    tint.b,
    pool.getColorAt(i1, tint).getHex()
  ];
  result["BatchedMesh.prototype.setMatrixAt"] = pool.setMatrixAt(i1, move) === pool;
  move.identity();
  result["BatchedMesh.prototype.getMatrixAt"] = [
    pool.getMatrixAt(i1, move) === move,
    move.elements.slice()
  ];
  const sorted = () => {};
  const noSort = pool.customSort === null;
  result["BatchedMesh.prototype.setCustomSort"] = [
    pool.setCustomSort(sorted) === pool,
    pool.customSort === sorted
  ];
  pool.setCustomSort(null);
  result["BatchedMesh.instance.customSort"] = [noSort, pool.customSort === null];
  function validates(method: string, index: number) {
    try {
      pool[method](index);
      return true;
    } catch {
      return false;
    }
  }
  result["BatchedMesh.prototype.validateInstanceId"] = [
    validates("validateInstanceId", i1),
    validates("validateInstanceId", 2),
    validates("validateInstanceId", -1)
  ];
  result["BatchedMesh.prototype.validateGeometryId"] = [
    validates("validateGeometryId", first),
    validates("validateGeometryId", 2),
    validates("validateGeometryId", -1)
  ];
  const quad = new THREE.BufferGeometry()
    .setFromPoints([
      new THREE.Vector3(0, 0, 0),
      new THREE.Vector3(2, 0, 0),
      new THREE.Vector3(0, 2, 0),
      new THREE.Vector3(2, 2, 0)
    ])
    .setIndex([0, 1, 2, 2, 1, 3]);
  let rejected = false;
  try {
    pool.setGeometryAt(second, quad);
  } catch {
    rejected = true;
  }
  result["BatchedMesh.prototype.setGeometryAt"] = [
    pool.setGeometryAt(first, quad),
    pool.getGeometryRangeAt(first),
    rejected,
    pool.getGeometryRangeAt(second)
  ];
  const removed = pool.deleteInstance(i0);
  const invalid = !validates("validateInstanceId", i0);
  const next = pool.addInstance(first);
  result["BatchedMesh.prototype.deleteInstance"] = [
    removed === pool,
    invalid,
    next,
    pool.getVisibleAt(next),
    pool.getMatrixAt(next, move).elements.slice(),
    pool.getColorAt(next, tint).getHex()
  ];
  const freed = pool.deleteGeometry(first);
  result["BatchedMesh.prototype.deleteGeometry"] = [
    freed === pool,
    pool.instanceCount,
    validates("validateGeometryId", first),
    validates("validateInstanceId", next),
    pool.getGeometryIdAt(i1),
    pool.unusedVertexCount
  ];
  const compacted = pool.optimize();
  const recycled = pool.addGeometry(tile);
  result["BatchedMesh.prototype.optimize"] = [
    compacted === pool,
    pool.getGeometryRangeAt(second),
    recycled,
    pool.getGeometryRangeAt(recycled),
    pool.unusedVertexCount,
    pool.unusedIndexCount
  ];
  const resized: any = new THREE.BatchedMesh(4, 20, 30, mat);
  const block = resized.addGeometry(tile, 5, 6);
  const low = resized.addInstance(block),
    high = resized.addInstance(block);
  resized.setMatrixAt(high, move);
  resized.deleteInstance(low);
  let shrinkRejected = false;
  try {
    resized.setInstanceCount(1);
  } catch {
    shrinkRejected = true;
  }
  const grown = resized.setInstanceCount(6);
  const reused = resized.addInstance(block);
  const retained = new THREE.Matrix4();
  resized.getMatrixAt(high, retained);
  resized.deleteInstance(high);
  resized.setInstanceCount(1);
  result["BatchedMesh.prototype.setInstanceCount"] = [
    shrinkRejected,
    grown === undefined,
    reused,
    retained.elements,
    resized.maxInstanceCount,
    resized.instanceCount
  ];
  let badVertex = false,
    badIndex = false,
    disposedBatches = 0;
  resized.geometry.addEventListener("dispose", () => {
    disposedBatches++;
  });
  try {
    resized.setGeometrySize(4, 10);
  } catch {
    badVertex = true;
  }
  try {
    resized.setGeometrySize(10, 5);
  } catch {
    badIndex = true;
  }
  const resizedResult = resized.setGeometrySize(9, 10);
  result["BatchedMesh.prototype.setGeometrySize"] = [
    badVertex,
    badIndex,
    disposedBatches,
    resizedResult === undefined,
    resized.unusedVertexCount,
    resized.unusedIndexCount,
    resized.getGeometryRangeAt(block)
  ];
  const defaultCull = resized.perObjectFrustumCulled,
    defaultSort = resized.sortObjects;
  resized.perObjectFrustumCulled = false;
  resized.sortObjects = false;
  resized.computeBoundingBox();
  const duplicate: any = new THREE.BatchedMesh(2, 12, 15, mat);
  const copiedBatch = duplicate.copy(resized);
  duplicate.setVisibleAt(reused, false);
  duplicate.boundingBox.min.x = -8;
  result["BatchedMesh.prototype.copy"] = [
    copiedBatch === duplicate,
    duplicate.geometry !== resized.geometry,
    duplicate.maxInstanceCount,
    duplicate.unusedVertexCount,
    duplicate.getGeometryRangeAt(block),
    resized.getVisibleAt(reused),
    duplicate.getVisibleAt(reused),
    resized.boundingBox.min.x
  ];
  result["BatchedMesh.instance.perObjectFrustumCulled"] = [
    defaultCull,
    duplicate.perObjectFrustumCulled
  ];
  result["BatchedMesh.instance.sortObjects"] = [defaultSort, duplicate.sortObjects];
  duplicate.geometry.addEventListener("dispose", () => {
    disposedBatches++;
  });
  result["BatchedMesh.prototype.dispose"] = [
    duplicate.dispose() === undefined,
    disposedBatches,
    resized.getVisibleAt(reused)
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
  result["ArrowHelper.instance.type"] = arrow.type;
  result["ArrowHelper.instance.line"] = [
    arrow.line.type,
    arrow.line.matrixAutoUpdate,
    (arrow.line.material as any).toneMapped,
    arrow.line.matrix.elements[5]
  ];
  result["ArrowHelper.instance.cone"] = [
    arrow.cone.type,
    arrow.cone.matrixAutoUpdate,
    (arrow.cone.material as any).toneMapped,
    arrow.cone.matrix.elements[13]
  ];
  const arrowDirection = (x: number, y: number, z: number) => {
    arrow.setDirection(new THREE.Vector3(x, y, z));
    return arrow.quaternion.toArray().map((n) => n + 0);
  };
  result["ArrowHelper.prototype.setDirection"] = [
    arrowDirection(0, -1, 0),
    arrowDirection(0, 1, 0),
    arrowDirection(0.6, 0, 0.8)
  ];
  arrow.setLength(1, 2, 3);
  const short = arrow.line.matrix.elements[5];
  arrow.setLength(5);
  result["ArrowHelper.prototype.setLength"] = [
    short,
    arrow.line.matrix.elements[5],
    arrow.cone.matrix.elements[13],
    arrow.cone.scale.toArray()
  ];
  arrow.setColor(0xaabbcc);
  result["ArrowHelper.prototype.setColor"] = [
    (arrow.line.material as any).color.getHex(),
    (arrow.cone.material as any).color.getHex(),
    arrow.line.material !== arrow.cone.material
  ];
  const replica = new THREE.ArrowHelper();
  const copied = replica.copy(arrow) === replica;
  arrow.setLength(10);
  result["ArrowHelper.prototype.copy"] = [
    copied,
    replica.children.length,
    replica.position.toArray(),
    replica.line !== arrow.line,
    replica.line.material === arrow.line.material,
    replica.cone.material === arrow.cone.material,
    replica.cone.position.y,
    replica.line.scale.y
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
  const lineColor = (line: any) => line.material.color.getHex();
  const ambient = new THREE.AmbientLight();
  result["AmbientLight.instance.type"] = ambient.type;
  result["AmbientLight.instance.isAmbientLight"] = ambient.isAmbientLight;
  result["DirectionalLight.instance.type"] = light.type;
  result["DirectionalLight.instance.isDirectionalLight"] = light.isDirectionalLight;
  result["HemisphereLight.instance.type"] = sky.type;
  result["HemisphereLight.instance.isHemisphereLight"] = sky.isHemisphereLight;
  const stand = new THREE.Group();
  stand.position.x = 3;
  stand.add(light);
  light.target.position.set(6, 0, -4);
  direction.color = 0xaabbcc;
  direction.update();
  result["DirectionalLight.instance.target"] = [
    light.target.isObject3D,
    light.target.position.toArray(),
    light.target.matrixWorld.elements[14]
  ];
  result["DirectionalLightHelper.instance.light"] = direction.light === light;
  result["DirectionalLightHelper.instance.color"] = direction.color;
  result["DirectionalLightHelper.instance.matrix"] = [
    direction.matrix === light.matrixWorld,
    direction.matrix.elements.slice(12, 15)
  ];
  result["DirectionalLightHelper.instance.matrixAutoUpdate"] =
    direction.matrixAutoUpdate;
  result["DirectionalLightHelper.instance.lightPlane"] = [
    direction.lightPlane.parent === direction,
    lineColor(direction.lightPlane)
  ];
  result["DirectionalLightHelper.instance.targetLine"] = [
    direction.targetLine.parent === direction,
    lineColor(direction.targetLine),
    direction.targetLine.scale.z
  ];
  light.target.position.z = 7;
  direction.update();
  result["DirectionalLightHelper.prototype.update"] = [
    direction.targetLine.scale.z,
    light.target.matrixWorld.elements[14]
  ];
  result["HemisphereLightHelper.instance.light"] = dome.light === sky;
  result["HemisphereLightHelper.instance.matrix"] = dome.matrix === sky.matrixWorld;
  result["HemisphereLightHelper.instance.matrixAutoUpdate"] = dome.matrixAutoUpdate;
  result["HemisphereLightHelper.instance.color"] = dome.color;
  dome.color = 0x112233;
  dome.update();
  result["HemisphereLightHelper.prototype.update"] = [
    dome.material.color.getHex(),
    dome.material.toneMapped,
    dome.material.fog
  ];
  bulb.position.set(-2, 3, 5);
  reach.color = 0x22cc33;
  reach.update();
  result["PointLightHelper.instance.light"] = reach.light === bulb;
  result["PointLightHelper.instance.color"] = reach.color;
  result["PointLightHelper.instance.matrix"] = [
    reach.matrix === bulb.matrixWorld,
    reach.matrix.elements.slice(12, 15)
  ];
  result["PointLightHelper.instance.matrixAutoUpdate"] = reach.matrixAutoUpdate;
  result["PointLightHelper.prototype.update"] = reach.material.color.getHex();
  stand.add(beam);
  spot.position.set(4, 5, 6);
  spot.distance = 0;
  beam.color = 0x117733;
  beam.update();
  result["SpotLightHelper.instance.light"] = beam.light === spot;
  result["SpotLightHelper.instance.color"] = beam.color;
  result["SpotLightHelper.instance.cone"] = [
    beam.cone.parent === beam,
    lineColor(beam.cone),
    beam.cone.scale.z
  ];
  result["SpotLightHelper.instance.matrixAutoUpdate"] = beam.matrixAutoUpdate;
  result["SpotLightHelper.prototype.update"] = [
    beam.matrix.elements.slice(12, 15),
    beam.matrixWorld.elements.slice(12, 15)
  ];
  const axisColors: any = axes.geometry.getAttribute("color");
  const version = axisColors.version;
  result["AxesHelper.prototype.setColors"] = [
    axes.setColors(0xff0000, 0x0000ff, 0x00ff00) === axes,
    axisColors === axes.geometry.getAttribute("color"),
    axisColors.version - version,
    axisColors.getX(0),
    axisColors.getZ(2),
    axisColors.getY(5)
  ];
  bounds.box.translate(new THREE.Vector3(2, -1, 4));
  bounds.updateMatrixWorld(true);
  result["Box3Helper.instance.box"] = [
    bounds.box.min.toArray(),
    bounds.box.max.toArray()
  ];
  result["Box3Helper.prototype.updateMatrixWorld"] = [
    bounds.matrixWorld.elements.slice(12, 15),
    bounds.scale.toArray()
  ];
  plane.plane.constant = -6;
  plane.size = 8;
  plane.updateMatrixWorld(true);
  result["PlaneHelper.instance.plane"] = plane.plane.constant;
  result["PlaneHelper.instance.size"] = plane.size;
  result["PlaneHelper.prototype.updateMatrixWorld"] = [
    plane.position.toArray(),
    plane.matrixWorld.elements.slice(12, 15),
    plane.scale.toArray()
  ];
  result["CameraHelper.instance.camera"] = view.camera === camera;
  result["CameraHelper.instance.matrix"] = view.matrix === camera.matrixWorld;
  result["CameraHelper.instance.matrixAutoUpdate"] = view.matrixAutoUpdate;
  result["BoxHelper.instance.matrixAutoUpdate"] = box.matrixAutoUpdate;
  result["SkeletonHelper.instance.root"] = guide.root === bone;
  result["SkeletonHelper.instance.isSkeletonHelper"] = guide.isSkeletonHelper;
  result["SkeletonHelper.instance.bones"] = [
    guide.bones.length,
    guide.bones[0] === bone,
    guide.bones[1] === child
  ];
  result["SkeletonHelper.instance.matrix"] = guide.matrix === bone.matrixWorld;
  result["SkeletonHelper.instance.matrixAutoUpdate"] = guide.matrixAutoUpdate;
  result["CameraHelper.instance.pointMap"] = view.pointMap;
  const linesBefore: any = view.geometry.getAttribute("position");
  const oldVersion = linesBefore.version;
  camera.zoom = 4;
  camera.updateProjectionMatrix();
  view.update();
  result["CameraHelper.prototype.update"] = [
    linesBefore === view.geometry.getAttribute("position"),
    linesBefore.version - oldVersion,
    Array.from(linesBefore.array)
  ];
  const red = new THREE.Color(0xff0000),
    green = new THREE.Color(0x00ff00),
    blueInk = new THREE.Color(0x0000ff);
  const palette: any = view.geometry.getAttribute("color");
  result["CameraHelper.prototype.setColors"] = [
    view.setColors(
      red,
      green,
      blueInk,
      new THREE.Color(0xabcdef),
      new THREE.Color(0x999999)
    ) === view,
    Array.from(palette.array)
  ];
  const shoulder = new THREE.Bone(),
    elbow = new THREE.Bone(),
    wrist = new THREE.Bone();
  shoulder.add(elbow);
  elbow.add(wrist);
  shoulder.position.set(10, 4, 7);
  shoulder.scale.set(2, 3, 4);
  elbow.position.y = 3;
  elbow.scale.x = 2;
  wrist.position.x = 4;
  shoulder.updateMatrixWorld(true);
  const chain = new THREE.SkeletonHelper(shoulder);
  const joints: any = chain.geometry.getAttribute("position");
  chain.updateMatrixWorld(true);
  const beforeMotion = Array.from(joints.array);
  wrist.position.x = -3;
  shoulder.updateMatrixWorld(true);
  chain.updateMatrixWorld(true);
  result["SkeletonHelper.prototype.updateMatrixWorld"] = [
    beforeMotion,
    Array.from(joints.array),
    joints === chain.geometry.getAttribute("position"),
    chain.matrixWorld.elements.slice(12, 15)
  ];
  const jointColors: any = chain.geometry.getAttribute("color");
  result["SkeletonHelper.prototype.setColors"] = [
    Array.from(jointColors.array),
    chain.setColors(red, blueInk) === chain,
    Array.from(jointColors.array)
  ];
  chain.dispose();
  const exhibit = new THREE.Group();
  exhibit.position.set(6, 8, -2);
  exhibit.scale.set(2, 3, 1);
  const triangle = new THREE.Mesh(tile, mat);
  triangle.position.set(1, 2, 3);
  triangle.rotation.z = Math.PI / 4;
  exhibit.add(triangle);
  const worldBox = new THREE.Box3();
  const coarse = worldBox.setFromObject(exhibit) === worldBox;
  const upper = worldBox.max.toArray();
  result["Box3.prototype.setFromObject"] = [
    coarse,
    upper,
    worldBox.setFromObject(exhibit, true) === worldBox,
    worldBox.min.toArray(),
    worldBox.max.toArray()
  ];
  result["Box3.prototype.expandByObject"] = [
    worldBox.expandByObject(placed) === worldBox,
    worldBox.min.toArray(),
    worldBox.max.toArray()
  ];
  const frame = new THREE.BoxHelper(exhibit);
  const framePoints = frame.geometry.getAttribute("position");
  result["BoxHelper.instance.object"] = [
    (frame as typeof frame & { object: unknown }).object === exhibit,
    framePoints.getZ(0)
  ];
  exhibit.position.z = 12;
  frame.update();
  result["BoxHelper.prototype.update"] = [
    framePoints === frame.geometry.getAttribute("position"),
    framePoints.getZ(0),
    frame.geometry.boundingSphere?.center.toArray()
  ];
  result["BoxHelper.prototype.setFromObject"] = [
    frame.setFromObject(placed) === frame,
    (frame as typeof frame & { object: unknown }).object === placed,
    framePoints.getX(0),
    framePoints.getX(1)
  ];
  const secondFrame = new THREE.BoxHelper(exhibit);
  result["BoxHelper.prototype.copy"] = [
    secondFrame.copy(frame, false) === secondFrame,
    (secondFrame as typeof frame & { object: unknown }).object === placed,
    secondFrame.geometry === frame.geometry,
    secondFrame.material === frame.material
  ];
  frame.dispose();
  const release = (helper: any, part: any) => {
    const events: string[] = [];
    part.geometry.addEventListener("dispose", () => {
      events.push("geometry");
    });
    part.material.addEventListener("dispose", () => {
      events.push("material");
    });
    helper.dispose();
    return events;
  };
  function releasePair(helper: any, first: any, second: any) {
    const events: string[] = [];
    first.geometry.addEventListener("dispose", () => events.push("first geometry"));
    first.material.addEventListener("dispose", () => events.push("first material"));
    second.geometry.addEventListener("dispose", () => events.push("second geometry"));
    second.material.addEventListener("dispose", () => events.push("second material"));
    helper.dispose();
    return events;
  }
  result["ArrowHelper.prototype.dispose"] = releasePair(arrow, arrow.line, arrow.cone);
  const fill = plane.children.find((child: any) => child.isMesh);
  result["PlaneHelper.prototype.dispose"] = releasePair(plane, plane, fill);
  const twoTone = new THREE.HemisphereLightHelper(sky, 3);
  const panel: any = twoTone.children[0];
  const paint = panel.geometry.getAttribute("color");
  result["HemisphereLightHelper.instance.material"] = [
    panel.material === twoTone.material,
    twoTone.material.type,
    (twoTone.material as any).wireframe,
    twoTone.material.vertexColors,
    paint.count,
    paint.getX(0),
    paint.getX(23)
  ];
  result["HemisphereLightHelper.prototype.dispose"] = release(twoTone, panel);
  result["AxesHelper.instance.type"] = axes.type;
  result["AxesHelper.prototype.dispose"] = release(axes, axes);
  result["GridHelper.instance.type"] = grid.type;
  result["GridHelper.prototype.dispose"] = release(grid, grid);
  result["PolarGridHelper.instance.type"] = polar.type;
  result["PolarGridHelper.prototype.dispose"] = release(polar, polar);
  result["Box3Helper.instance.type"] = bounds.type;
  result["Box3Helper.prototype.dispose"] = release(bounds, bounds);
  result["BoxHelper.instance.type"] = box.type;
  result["BoxHelper.prototype.dispose"] = release(box, box);
  result["PlaneHelper.instance.type"] = plane.type;
  result["CameraHelper.instance.type"] = view.type;
  result["CameraHelper.prototype.dispose"] = release(view, view);
  result["SkeletonHelper.instance.type"] = guide.type;
  result["SkeletonHelper.prototype.dispose"] = release(guide, guide);
  result["DirectionalLightHelper.instance.type"] = direction.type;
  result["DirectionalLightHelper.prototype.dispose"] = release(
    direction,
    direction.lightPlane
  );
  result["HemisphereLightHelper.instance.type"] = dome.type;
  result["PointLightHelper.instance.type"] = reach.type;
  result["PointLightHelper.prototype.dispose"] = release(reach, reach);
  result["SpotLightHelper.instance.type"] = beam.type;
  result["SpotLightHelper.prototype.dispose"] = release(beam, beam.cone);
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
  const twin = new THREE.SkinnedMesh();
  const twinBind = twin.bindMatrix;
  const copiedSkin = twin.copy(skin, false);
  result["SkinnedMesh.prototype.copy"] = [
    copiedSkin === twin,
    twin.skeleton === rig,
    twin.geometry === skin.geometry,
    twin.material === skin.material,
    twin.bindMode,
    twin.bindMatrix === twinBind,
    twin.bindMatrix !== skin.bindMatrix,
    twin.bindMatrix.elements[12],
    twin.bindMatrixInverse !== skin.bindMatrixInverse,
    twin.bindMatrixInverse.elements[12],
    twin.boundingBox !== skin.boundingBox,
    twin.boundingBox?.max.toArray(),
    twin.boundingSphere !== skin.boundingSphere,
    twin.boundingSphere?.radius,
    twin.getVertexPosition(0, vertex).toArray()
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
  result["Line.instance.geometry"] = line.geometry === geo;
  result["Line.instance.material"] = line.material === line.clone().material;
  result["Line.instance.type"] = line.type;
  result["Line.instance.isLine"] = line.isLine;
  result["LineLoop.instance.type"] = loop.type;
  result["LineLoop.instance.isLineLoop"] = loop.isLineLoop;
  result["LineSegments.instance.type"] = pairs.type;
  result["LineSegments.instance.isLineSegments"] = pairs.isLineSegments;
  const distances = () => [
    geo.getAttribute("lineDistance").getX(1),
    geo.getAttribute("lineDistance").getX(2),
    geo.getAttribute("lineDistance").getX(3)
  ];
  result["Line.prototype.computeLineDistances"] = [
    line.computeLineDistances() === line,
    distances()
  ];
  result["LineSegments.prototype.computeLineDistances"] = [
    pairs.computeLineDistances() === pairs,
    distances()
  ];
  result["Points.instance.geometry"] = points.geometry === geo;
  result["Points.instance.material"] = points.material === dots.material;
  result["Points.instance.type"] = points.type;
  result["Points.instance.isPoints"] = points.isPoints;
  const lineCopy = new THREE.Line(),
    cloudCopy = new THREE.Points();
  line.position.z = 2;
  points.position.y = 3;
  result["Line.prototype.copy"] = [
    lineCopy.copy(line) === lineCopy,
    lineCopy.geometry === geo,
    lineCopy.material === line.material,
    lineCopy.position.toArray()
  ];
  result["Points.prototype.copy"] = [
    cloudCopy.copy(points) === cloudCopy,
    cloudCopy.geometry === geo,
    cloudCopy.material === points.material,
    cloudCopy.position.toArray()
  ];
  result["Sprite.instance.type"] = sprite.type;
  result["Sprite.instance.isSprite"] = sprite.isSprite;
  result["Sprite.instance.center"] = copy.center.toArray();
  result["Sprite.instance.count"] = sprite.count;
  result["Sprite.instance.material"] = sprite.material === copy.material;
  const spritePositions = sprite.geometry.getAttribute("position"),
    spriteUv = sprite.geometry.getAttribute("uv");
  result["Sprite.instance.geometry"] = [
    sprite.geometry === copy.geometry,
    sprite.geometry.index!.count,
    spritePositions.count,
    spritePositions.getX(0),
    spritePositions.getY(2),
    spriteUv.getX(1),
    spriteUv.getY(3)
  ];
  const stamp = new THREE.Sprite();
  result["Sprite.prototype.copy"] = [
    stamp.copy(copy) === stamp,
    stamp.center !== copy.center,
    stamp.center.toArray(),
    stamp.material === copy.material
  ];
  const surface = new THREE.BufferGeometry().setFromPoints([
    new THREE.Vector3(2, 0, -1),
    new THREE.Vector3(4, 1, 3)
  ]);
  const jaw = new THREE.Float32BufferAttribute([3, 1, 2, 2, 5, 1], 3),
    lift = new THREE.Float32BufferAttribute([4, 1, 3, 0, 2, 1], 3);
  jaw.name = "jaw";
  surface.morphAttributes.position = [jaw, lift];
  const body = new THREE.Mesh(surface, mat),
    strand = new THREE.Line(surface),
    cloud = new THREE.Points(surface);
  result["Mesh.instance.type"] = body.type;
  result["Mesh.instance.count"] = body.count;
  result["Mesh.instance.isMesh"] = body.isMesh;
  result["Mesh.instance.geometry"] = body.geometry === surface;
  result["Mesh.instance.material"] = body.material === mat;
  result["Mesh.instance.morphTargetDictionary"] = body.morphTargetDictionary;
  result["Mesh.instance.morphTargetInfluences"] = body.morphTargetInfluences!.slice();
  result["Line.instance.morphTargetDictionary"] = strand.morphTargetDictionary;
  result["Line.instance.morphTargetInfluences"] = strand.morphTargetInfluences!.slice();
  result["Points.instance.morphTargetDictionary"] = cloud.morphTargetDictionary;
  result["Points.instance.morphTargetInfluences"] =
    cloud.morphTargetInfluences!.slice();
  body.morphTargetInfluences![0] = 0.25;
  body.morphTargetInfluences![1] = 0.5;
  const outputVertex = new THREE.Vector3();
  const wrote = body.getVertexPosition(1, outputVertex) === outputVertex;
  const absolute = outputVertex.toArray();
  surface.morphTargetsRelative = true;
  result["Mesh.prototype.getVertexPosition"] = [
    wrote,
    absolute,
    body.getVertexPosition(1, outputVertex).toArray(),
    surface.getAttribute("position").getZ(1)
  ];
  const bodyCopy = new THREE.Mesh(geo, mat);
  result["Mesh.prototype.copy"] = [
    bodyCopy.copy(body) === bodyCopy,
    bodyCopy.geometry === surface,
    bodyCopy.material === mat,
    bodyCopy.morphTargetInfluences !== body.morphTargetInfluences,
    bodyCopy.morphTargetDictionary !== body.morphTargetDictionary,
    bodyCopy.getVertexPosition(1, outputVertex).toArray()
  ];
  strand.morphTargetInfluences![0] = 1;
  cloud.morphTargetInfluences![0] = 0.5;
  lift.name = "lift";
  surface.morphAttributes.position = [lift];
  result["Mesh.prototype.updateMorphTargets"] = [
    body.updateMorphTargets() === undefined,
    body.morphTargetInfluences,
    body.morphTargetDictionary
  ];
  result["Line.prototype.updateMorphTargets"] = [
    strand.updateMorphTargets() === undefined,
    strand.morphTargetInfluences,
    strand.morphTargetDictionary
  ];
  result["Points.prototype.updateMorphTargets"] = [
    cloud.updateMorphTargets() === undefined,
    cloud.morphTargetInfluences,
    cloud.morphTargetDictionary
  ];
  return result;
}
