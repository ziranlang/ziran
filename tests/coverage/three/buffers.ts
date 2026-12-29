import * as THREE from "three";

// Execute this same function against r180 and the portable Three entry. Use
// the public array of a float attribute to get each host's native storage.
export function buffers() {
  const result: any = {};
  const raw = new THREE.Float32BufferAttribute([1, 2, 3, 4, 5, 6], 1).array;
  const base = new THREE.BufferAttribute(raw, 3);
  base.setXYZ(1, -2, 3, 4);
  base.setUsage(THREE.DynamicDrawUsage);
  base.addUpdateRange(3, 3);
  result.BufferAttribute = [
    base.count,
    base.usage,
    base.getZ(1),
    raw[3],
    base.updateRanges[0].start
  ];
  const interleaved = new THREE.InterleavedBuffer(raw, 3);
  function uploads(storage: any, key: string) {
    const calls: number[] = [];
    const first = () => {
      calls.push(1);
    };
    const second = () => {
      calls.push(2);
    };
    const empty = storage.onUploadCallback() === undefined;
    const chain = storage.onUpload(first) === storage;
    storage.onUploadCallback();
    result[key + "onUpload"] = [
      chain,
      storage.onUploadCallback === first,
      storage.onUpload(second) === storage,
      storage.onUploadCallback === second
    ];
    storage.onUploadCallback();
    result[key + "onUploadCallback"] = [empty, calls];
  }
  uploads(base, "BufferAttribute.prototype.");
  uploads(interleaved, "InterleavedBuffer.prototype.");
  interleaved.setUsage(THREE.StreamDrawUsage).set([8, 9], 1);
  result.InterleavedBuffer = [
    interleaved.stride,
    interleaved.count,
    interleaved.usage,
    raw[1],
    raw[2]
  ];
  const uv = new THREE.InterleavedBufferAttribute(interleaved, 2, 1);
  uv.setXY(1, 7, 12);
  result.InterleavedBufferAttribute = [
    uv.count,
    uv.getX(0),
    uv.getY(1),
    raw[3],
    raw[4],
    raw[5]
  ];
  const instanced = new THREE.InstancedBufferAttribute(raw, 2, false, 4);
  instanced.setY(1, 13);
  result.InstancedBufferAttribute = [
    instanced.meshPerAttribute,
    instanced.count,
    raw[3]
  ];
  const packed = new THREE.InstancedInterleavedBuffer(raw, 2, 5);
  packed.set([4, 8], 2);
  result.InstancedInterleavedBuffer = [
    packed.meshPerAttribute,
    packed.stride,
    packed.count,
    raw[3]
  ];
  const gpu = new THREE.GLBufferAttribute({}, 5126, 3, 4, 2);
  gpu.setCount(4).setType(5123, 2).setItemSize(1);
  result.GLBufferAttribute = [
    gpu.type,
    gpu.count,
    gpu.itemSize,
    gpu.elementSize,
    gpu.normalized
  ];
  const half = new THREE.Float16BufferAttribute([0, 0, 0, 0], 2);
  half.setXY(0, -1.5, 0.5).setXY(1, 0.03125, 400);
  result.Float16BufferAttribute = [
    half.array[0],
    half.getY(0),
    half.getX(1),
    half.array[3]
  ];
  result.DataUtils = [
    THREE.DataUtils.toHalfFloat(-12.34),
    THREE.DataUtils.toHalfFloat(65504),
    THREE.DataUtils.toHalfFloat(0.00001),
    THREE.DataUtils.fromHalfFloat(0xc100)
  ];
  const float = new THREE.Float32BufferAttribute([0.1, 2, 3, 4], 2);
  float.setXY(1, 12.25, -4);
  result.Float32BufferAttribute = [
    Math.round(float.getX(0) * 1e10),
    float.getX(1),
    float.getY(1)
  ];
  const signed = new THREE.Int8BufferAttribute([-129, 128, -3, 6], 2);
  signed.setY(1, 319);
  result.Int8BufferAttribute = [signed.getX(0), signed.getY(0), signed.getY(1)];
  const bytes = new THREE.Uint8BufferAttribute([-1, 258, 0, 0], 2, true);
  bytes.setXY(1, 0.5, 1);
  result.Uint8BufferAttribute = [
    bytes.getX(0),
    bytes.array[1],
    bytes.array[2],
    bytes.getY(1)
  ];
  const clipped = new THREE.Uint8ClampedBufferAttribute([-9, 8.5, 9.5, 0], 2);
  clipped.setY(1, 326);
  result.Uint8ClampedBufferAttribute = [
    clipped.getX(0),
    clipped.getY(0),
    clipped.getX(1),
    clipped.getY(1)
  ];
  const shorts = new THREE.Int16BufferAttribute([32768, 0], 2, true);
  shorts.setY(0, -0.5);
  result.Int16BufferAttribute = [shorts.getX(0), shorts.array[1]];
  const words = new THREE.Uint16BufferAttribute([65537, 0], 2);
  words.setY(0, -3);
  result.Uint16BufferAttribute = [words.getX(0), words.getY(0)];
  const ints = new THREE.Int32BufferAttribute([2147483648, 0], 2);
  ints.setComponent(0, 1, 4294967295);
  result.Int32BufferAttribute = [ints.getX(0), ints.getComponent(0, 1)];
  const indices = new THREE.Uint32BufferAttribute([-1, 0], 2);
  indices.setY(0, 4294967315);
  result.Uint32BufferAttribute = [indices.getX(0), indices.getY(0)];
  const geo = new THREE.BufferGeometry();
  geo.setFromPoints([
    new THREE.Vector3(0, 0, 0),
    new THREE.Vector3(2, 0, 1),
    new THREE.Vector3(0, 2, 2)
  ]);
  geo.setIndex([0, 2, 1]);
  geo.scale(3, 2, 1).translate(1, 0, -1);
  const positions = geo.getAttribute("position");
  result.BufferGeometry = [
    positions.getX(1),
    positions.getZ(2),
    geo.getIndex()!.getX(1),
    geo.hasAttribute("position")
  ];
  const copies = new THREE.InstancedBufferGeometry();
  copies.setAttribute("offset", instanced);
  copies.instanceCount = 2;
  result.InstancedBufferGeometry = [
    copies.type,
    copies.instanceCount,
    copies.getAttribute("offset").getY(0)
  ];
  // Observe both a setter's return value and the data seen through the public
  // getters. Use two records so stride and offset errors are observable.
  // These runtime flags are inventoried from the upstream constructor. Some
  // are absent from the TypeScript declarations of one or both libraries.
  function marker(value: any, name: string) {
    return value[name];
  }
  function components(type: string, attr: any) {
    const key = type + ".prototype.";
    result[key + "setX"] = [attr.setX(1, -3) === attr, attr.getX(1), attr.getX(0)];
    result[key + "setY"] = [attr.setY(1, 1.25) === attr, attr.getY(1), attr.getY(0)];
    result[key + "setZ"] = [attr.setZ(1, -0.5) === attr, attr.getZ(1), attr.getZ(0)];
    result[key + "setW"] = [attr.setW(1, 64) === attr, attr.getW(1), attr.getW(0)];
    result[key + "setXY"] = [attr.setXY(0, 2, 4) === attr, attr.getX(0), attr.getY(0)];
    result[key + "setXYZ"] = [
      attr.setXYZ(1, 5, 7, 9) === attr,
      attr.getX(1),
      attr.getY(1),
      attr.getZ(1),
      attr.getW(1)
    ];
    result[key + "setXYZW"] = [
      attr.setXYZW(0, 0.125, 11, 12, 13) === attr,
      attr.getX(0),
      attr.getY(0),
      attr.getZ(0),
      attr.getW(0)
    ];
    result[key + "getX"] = [attr.getX(0), attr.getX(1)];
    result[key + "getY"] = [attr.getY(0), attr.getY(1)];
    result[key + "getZ"] = [attr.getZ(0), attr.getZ(1)];
    result[key + "getW"] = [attr.getW(0), attr.getW(1)];
  }
  function storage(type: string, attr: any) {
    const key = type + ".prototype.";
    result[type + ".instance.version"] = attr.version;
    result[type + ".instance.count"] = attr.count;
    result[type + ".instance.usage"] = attr.usage;
    result[key + "setUsage"] = [
      attr.setUsage(THREE.DynamicDrawUsage) === attr,
      attr.usage
    ];
    result[key + "set"] = [
      attr.set([6, 9], 2) === attr,
      attr.array[1],
      attr.array[2],
      attr.array[3],
      attr.array[4]
    ];
    attr.addUpdateRange(0, 2);
    attr.addUpdateRange(5, 2);
    result[key + "addUpdateRange"] = [
      attr.updateRanges.length,
      attr.updateRanges[0].start,
      attr.updateRanges[1].count
    ];
    result[type + ".instance.updateRanges"] = [
      attr.updateRanges[0].count,
      attr.updateRanges[1].start
    ];
    attr.clearUpdateRanges();
    result[key + "clearUpdateRanges"] = attr.updateRanges.length;
  }
  function indexed(type: string, attr: any) {
    const key = type + ".prototype.";
    result[key + "getComponent"] = [attr.getComponent(0, 3), attr.getComponent(1, 0)];
    result[key + "setComponent"] = [
      attr.setComponent(1, 2, 35) === attr,
      attr.getZ(1),
      attr.getZ(0)
    ];
    result[type + ".instance.itemSize"] = attr.itemSize;
    result[type + ".instance.normalized"] = attr.normalized;
    result[type + ".instance.name"] = attr.name;
  }
  const floats = new THREE.Float32BufferAttribute([1, 2, 3, 4, 5, 6, 7, 8], 1).array;
  const plain = new THREE.BufferAttribute(floats, 4);
  components("BufferAttribute", plain);
  indexed("BufferAttribute", plain);
  storage("BufferAttribute", plain);
  result["BufferAttribute.instance.array"] = [plain.array === floats, floats[6]];
  result["BufferAttribute.instance.isBufferAttribute"] = marker(
    plain,
    "isBufferAttribute"
  );
  const rows = new THREE.Float32BufferAttribute([-50, 1, 2, 3, 4, -51, 5, 6, 7, 8], 1)
    .array;
  const shared = new THREE.InterleavedBuffer(rows, 5);
  const view = new THREE.InterleavedBufferAttribute(shared, 4, 1);
  components("InterleavedBufferAttribute", view);
  indexed("InterleavedBufferAttribute", view);
  result["InterleavedBufferAttribute.prototype.array"] = [
    view.array === rows,
    rows[0],
    rows[5],
    rows[8]
  ];
  result["InterleavedBufferAttribute.prototype.count"] = view.count;
  result["InterleavedBufferAttribute.instance.data"] = view.data === shared;
  result["InterleavedBufferAttribute.instance.offset"] = view.offset;
  result["InterleavedBufferAttribute.instance.isInterleavedBufferAttribute"] = marker(
    view,
    "isInterleavedBufferAttribute"
  );
  storage("InterleavedBuffer", shared);
  result["InterleavedBuffer.instance.array"] = [shared.array === rows, rows[3]];
  result["InterleavedBuffer.instance.stride"] = shared.stride;
  result["InterleavedBuffer.instance.isInterleavedBuffer"] = marker(
    shared,
    "isInterleavedBuffer"
  );
  // GLBufferAttribute retains an opaque handle. These checks exercise the
  // descriptor API and versioning without issuing GPU calls.
  const glField = "GLBufferAttribute.instance.",
    glMethod = "GLBufferAttribute.prototype.";
  const handle = {},
    replacement = {};
  const stream = new THREE.GLBufferAttribute(handle, 5126, 3, 4, 6, true);
  result[glField + "buffer"] = stream.buffer === handle;
  result[glField + "isGLBufferAttribute"] = marker(stream, "isGLBufferAttribute");
  result[glField + "count"] = stream.count;
  result[glField + "type"] = stream.type;
  result[glField + "itemSize"] = stream.itemSize;
  result[glField + "elementSize"] = stream.elementSize;
  result[glField + "normalized"] = [stream.normalized, gpu.normalized];
  result[glField + "name"] = [stream.name, (stream.name = "vertices"), stream.name];
  result[glMethod + "setBuffer"] = [
    stream.setBuffer(replacement) === stream,
    stream.buffer === replacement,
    stream.buffer === handle
  ];
  result[glMethod + "setType"] = [
    stream.setType(5123, 2) === stream,
    stream.type,
    stream.elementSize
  ];
  result[glMethod + "setCount"] = [stream.setCount(12) === stream, stream.count];
  result[glMethod + "setItemSize"] = [
    stream.setItemSize(2) === stream,
    stream.itemSize
  ];
  result[glField + "version"] = stream.version;
  function dirty(type: string, target: any, targetStorage: any) {
    const versions = [targetStorage.version];
    for (const flag of [true, false, 1, true]) {
      target.needsUpdate = flag;
      versions.push(targetStorage.version);
    }
    result[type + ".prototype.needsUpdate"] = [
      versions,
      target.needsUpdate === undefined
    ];
  }
  dirty("GLBufferAttribute", stream, stream);
  dirty("BufferAttribute", plain, plain);
  dirty("InterleavedBuffer", shared, shared);
  dirty("InterleavedBufferAttribute", view, shared);
  const attrKey = "BufferAttribute.prototype.",
    rowKey = "InterleavedBuffer.prototype.";
  const sourceAttr = new THREE.Float32BufferAttribute([1, 2, 3, 4, 5, 6], 3);
  sourceAttr.name = "normal";
  sourceAttr.setUsage(THREE.DynamicDrawUsage);
  const destAttr = new THREE.Float32BufferAttribute([0, 1, 2, 3], 2);
  result["BufferAttribute.instance.id"] = [
    Number.isInteger(sourceAttr.id),
    destAttr.id === sourceAttr.id + 1,
    Object.keys(sourceAttr).includes("id")
  ];
  result["BufferAttribute.instance.gpuType"] = [
    sourceAttr.gpuType,
    (sourceAttr.gpuType = THREE.IntType),
    sourceAttr.gpuType
  ];
  result[attrKey + "copyAt"] = [
    destAttr.copyAt(0, sourceAttr, 1) === destAttr,
    Array.from(destAttr.array)
  ];
  result[attrKey + "copyArray"] = [
    destAttr.copyArray([9, 8, 7]) === destAttr,
    Array.from(destAttr.array)
  ];
  result[attrKey + "copy"] = [
    destAttr.copy(sourceAttr) === destAttr,
    destAttr.name,
    destAttr.count,
    destAttr.itemSize,
    destAttr.normalized,
    destAttr.usage,
    destAttr.gpuType,
    destAttr.array !== sourceAttr.array,
    Array.from(destAttr.array)
  ];
  const clonedAttr = sourceAttr.clone();
  clonedAttr.setZ(0, 17);
  result[attrKey + "clone"] = [
    clonedAttr !== sourceAttr,
    clonedAttr.name,
    clonedAttr.usage,
    clonedAttr.gpuType,
    clonedAttr.getZ(0),
    sourceAttr.getZ(0)
  ];
  const ibSource = new THREE.InterleavedBuffer(sourceAttr.array, 3).setUsage(
    THREE.DynamicDrawUsage
  );
  const ibDest = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([10, 20, 30, 40], 2).array,
    2
  );
  const linkedView = new THREE.InterleavedBufferAttribute(ibDest, 2, 1);
  result["InterleavedBuffer.instance.uuid"] = [
    ibSource.uuid.length,
    ibSource.uuid[14],
    ibSource.uuid !== ibDest.uuid
  ];
  result[rowKey + "copyAt"] = [
    // The r180 implementation reads stride from a buffer. Its declaration
    // incorrectly specifies an attribute view here.
    (
      ibDest as unknown as {
        copyAt(i: number, source: typeof ibSource, j: number): unknown;
      }
    ).copyAt(1, ibSource, 0) === ibDest,
    Array.from(ibDest.array)
  ];
  result[rowKey + "copy"] = [
    ibDest.copy(ibSource) === ibDest,
    ibDest.array !== ibSource.array,
    ibDest.count,
    ibDest.stride,
    ibDest.usage,
    linkedView.array === ibDest.array,
    linkedView.count,
    linkedView.getX(1),
    Array.from(ibDest.array)
  ];
  const destInstanced = new THREE.InstancedBufferAttribute(destAttr.array, 3);
  result["InstancedBufferAttribute.instance.isInstancedBufferAttribute"] = marker(
    instanced,
    "isInstancedBufferAttribute"
  );
  result["InstancedBufferAttribute.prototype.copy"] = [
    destInstanced.copy(instanced) === destInstanced,
    destInstanced.meshPerAttribute,
    destInstanced.itemSize,
    destInstanced.array !== instanced.array
  ];
  const destPacked = new THREE.InstancedInterleavedBuffer(destAttr.array, 3);
  result["InstancedInterleavedBuffer.instance.isInstancedInterleavedBuffer"] = marker(
    packed,
    "isInstancedInterleavedBuffer"
  );
  result["InstancedInterleavedBuffer.prototype.copy"] = [
    destPacked.copy(packed) === destPacked,
    destPacked.meshPerAttribute,
    destPacked.stride,
    destPacked.array !== packed.array
  ];
  const fromBytes = new THREE.Uint8BufferAttribute([0, 127, 255], 3, true);
  const encoded = fromBytes.toJSON();
  fromBytes.setX(0, 1);
  result[attrKey + "toJSON"] = [
    sourceAttr.toJSON(),
    encoded,
    fromBytes.getX(0),
    plain.toJSON()
  ];
  result["InstancedBufferAttribute.prototype.toJSON"] = destInstanced.toJSON();
  function mapRows(type: string, target: any) {
    const key = type + ".prototype.";
    const translation = new THREE.Matrix4().makeTranslation(3, 5, 7);
    const normal = new THREE.Matrix3().set(0, -1, 0, 1, 0, 0, 0, 0, 1);
    result[key + "applyMatrix4"] = [
      target.applyMatrix4(translation) === target,
      Array.from(target.array)
    ];
    result[key + "applyNormalMatrix"] = [
      target.applyNormalMatrix(normal) === target,
      Array.from(target.array)
    ];
    result[key + "transformDirection"] = [
      target.transformDirection(translation) === target,
      Array.from(target.array)
    ];
  }
  const positionRows = new THREE.Float32BufferAttribute([-2, -5, -7, -3, -1, -7], 3);
  const strided = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([44, -2, -5, -7, 45, -3, -1, -7], 4).array,
    4
  );
  mapRows("BufferAttribute", positionRows);
  mapRows(
    "InterleavedBufferAttribute",
    new THREE.InterleavedBufferAttribute(strided, 3, 1)
  );
  // The second pair needs Float32 rounding after normalization, even with
  // an interleaved view and a nonzero offset into the backing array.
  const mixedRows = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([13, 3, 4, 0, 17, -2, 1, 3], 4).array,
    4
  );
  const directions = new THREE.InterleavedBufferAttribute(mixedRows, 3, 1);
  directions.applyNormalMatrix(new THREE.Matrix3());
  result["InterleavedBufferAttribute.prototype.applyNormalMatrix"].push(
    Array.from(mixedRows.array)
  );
  const tangentRows = new THREE.Float32BufferAttribute([0, 0, 0, -1, 2, -3, 4, 1], 4);
  const shearDirection = new THREE.Matrix4()
    .makeShear(1, 2, 3, 4, 5, 6)
    .setPosition(5, 7, 9);
  tangentRows.transformDirection(shearDirection);
  result[attrKey + "transformDirection"].push(Array.from(tangentRows.array));
  const zeroAndUnit = new THREE.Float32BufferAttribute([0, 0, 0, 1, 2, 3], 3);
  zeroAndUnit.applyNormalMatrix(new THREE.Matrix3().getNormalMatrix(shearDirection));
  result[attrKey + "applyNormalMatrix"].push(Array.from(zeroAndUnit.array));
  const transform2 = new THREE.Matrix3().makeTranslation(2, 4);
  const pairAttr = new THREE.Float32BufferAttribute([1, 2, 3, 4], 2);
  result[attrKey + "applyMatrix3"] = [
    pairAttr.applyMatrix3(transform2) === pairAttr,
    Array.from(pairAttr.array),
    Array.from(positionRows.applyMatrix3(transform2).array)
  ];
  const bits = new THREE.Float16BufferAttribute([0, 0, 0, 0, 0, 0, 0, 0], 4);
  components("Float16BufferAttribute", bits);
  result["Float16BufferAttribute.instance.isFloat16BufferAttribute"] = marker(
    bits,
    "isFloat16BufferAttribute"
  );
  result["DataUtils.toHalfFloat"] = [
    THREE.DataUtils.toHalfFloat(-0.25),
    THREE.DataUtils.toHalfFloat(65504)
  ];
  result["DataUtils.fromHalfFloat"] = [
    THREE.DataUtils.fromHalfFloat(0x3800),
    THREE.DataUtils.fromHalfFloat(0xc000)
  ];
  result["InstancedBufferAttribute.instance.meshPerAttribute"] =
    instanced.meshPerAttribute;
  result["InstancedInterleavedBuffer.instance.meshPerAttribute"] =
    packed.meshPerAttribute;
  result["InstancedBufferGeometry.instance.instanceCount"] = copies.instanceCount;
  const instances = new THREE.InstancedBufferGeometry();
  result["InstancedBufferGeometry.instance.type"] = instances.type;
  result["InstancedBufferGeometry.instance.isInstancedBufferGeometry"] =
    instances.isInstancedBufferGeometry;
  result["InstancedBufferGeometry.prototype.copy"] = [
    instances.copy(copies) === instances,
    instances.instanceCount,
    instances.getAttribute("offset") !== instanced,
    instances.getAttribute("offset").getY(0)
  ];
  const geometry = new THREE.BufferGeometry();
  const coords = new THREE.Float32BufferAttribute([-1, 2, 3, 4, -5, 6], 3);
  result["BufferGeometry.instance.type"] = geometry.type;
  result["BufferGeometry.instance.isBufferGeometry"] = marker(
    geometry,
    "isBufferGeometry"
  );
  result["BufferGeometry.prototype.setAttribute"] = [
    geometry.setAttribute("position", coords) === geometry,
    geometry.getAttribute("position") === coords
  ];
  result["BufferGeometry.instance.attributes"] =
    geometry.attributes.position === coords;
  result["BufferGeometry.prototype.hasAttribute"] = [
    geometry.hasAttribute("position"),
    geometry.hasAttribute("color")
  ];
  result["BufferGeometry.prototype.getAttribute"] = geometry
    .getAttribute("position")
    .getY(1);
  result["BufferGeometry.prototype.scale"] = [
    geometry.scale(2, 3, -1) === geometry,
    coords.getX(0),
    coords.getY(1),
    coords.getZ(0),
    coords.version
  ];
  result["BufferGeometry.prototype.translate"] = [
    geometry.translate(3, -2, 8) === geometry,
    coords.getX(1),
    coords.getY(0),
    coords.getZ(1),
    coords.version
  ];
  result["BufferGeometry.prototype.deleteAttribute"] = [
    geometry.deleteAttribute("position") === geometry,
    geometry.hasAttribute("position")
  ];
  result["BufferGeometry.prototype.setIndex"] = [
    geometry.setIndex([1, 65536, 0]) === geometry,
    geometry.getIndex()!.getX(1)
  ];
  result["BufferGeometry.instance.index"] = geometry.index === geometry.getIndex();
  result["BufferGeometry.prototype.getIndex"] = [
    geometry.getIndex()!.count,
    geometry.getIndex()!.getX(0)
  ];
  geometry.setFromPoints([new THREE.Vector3(-3, 7, 2), new THREE.Vector3(1, 0, 8)]);
  result["BufferGeometry.prototype.setFromPoints"] = [
    geometry.getAttribute("position").getX(0),
    geometry.getAttribute("position").getZ(1)
  ];
  const indexedMesh = new THREE.BufferGeometry();
  const next = new THREE.BufferGeometry();
  const fields = "BufferGeometry.instance.",
    methods = "BufferGeometry.prototype.";
  result[fields + "id"] = [Number.isInteger(indexedMesh.id), next.id > indexedMesh.id];
  result[fields + "uuid"] = [
    indexedMesh.uuid.length,
    indexedMesh.uuid !== next.uuid,
    indexedMesh.uuid[14]
  ];
  result[fields + "name"] = [indexedMesh.name, (indexedMesh.name = "triangle")];
  result[fields + "userData"] = [
    Object.keys(indexedMesh.userData),
    (indexedMesh.userData.label = "primary"),
    Object.keys(next.userData)
  ];
  result[fields + "groups"] = [
    indexedMesh.groups.length,
    indexedMesh.groups !== next.groups
  ];
  result[fields + "drawRange"] = [
    indexedMesh.drawRange.start,
    indexedMesh.drawRange.count === Infinity
  ];
  result[fields + "indirect"] = indexedMesh.indirect === null;
  const cmd: any = new THREE.Uint32BufferAttribute([3, 1, 0, 0, 0], 1);
  result[methods + "setIndirect"] = [
    indexedMesh.setIndirect(cmd) === indexedMesh,
    indexedMesh.indirect === cmd
  ];
  result[methods + "getIndirect"] = [
    indexedMesh.getIndirect() === cmd,
    indexedMesh.setIndirect(null).getIndirect() === null
  ];
  const range = indexedMesh.drawRange;
  indexedMesh.setDrawRange(3, 3);
  result[methods + "setDrawRange"] = [
    range === indexedMesh.drawRange,
    range.start,
    range.count
  ];
  indexedMesh.addGroup(0, 3);
  indexedMesh.addGroup(3, 3, 7);
  result[methods + "addGroup"] = indexedMesh.groups.map((g) => [
    g.start,
    g.count,
    g.materialIndex
  ]);
  indexedMesh.setAttribute(
    "position",
    new THREE.Float32BufferAttribute([0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1], 3)
  );
  indexedMesh.setIndex([0, 1, 2, 0, 2, 3]);
  const morph = new THREE.Float32BufferAttribute(
    [0, 0, 0, 1, 2, 0, 0, 1, 0, 0, 0, 1],
    3
  );
  result[fields + "morphAttributes"] = [
    Object.keys(indexedMesh.morphAttributes),
    indexedMesh.morphAttributes !== next.morphAttributes
  ];
  indexedMesh.morphAttributes.position = [morph];
  result[fields + "morphTargetsRelative"] = [
    indexedMesh.morphTargetsRelative,
    (indexedMesh.morphTargetsRelative = true)
  ];
  const boundsMesh = indexedMesh.clone();
  result[fields + "boundingBox"] = [
    boundsMesh.boundingBox === null,
    next.boundingBox === null
  ];
  result[fields + "boundingSphere"] = [
    boundsMesh.boundingSphere === null,
    next.boundingSphere === null
  ];
  const emptyMesh = new THREE.BufferGeometry();
  emptyMesh.computeBoundingBox();
  emptyMesh.computeBoundingSphere();
  const readBounds = () => [
    boundsMesh.boundingBox!.min.toArray(),
    boundsMesh.boundingBox!.max.toArray(),
    boundsMesh.boundingSphere!.center.toArray(),
    boundsMesh.boundingSphere!.radius
  ];
  const noReturnBox = boundsMesh.computeBoundingBox() === undefined;
  const noReturnSphere = boundsMesh.computeBoundingSphere() === undefined;
  const firstBounds = readBounds();
  const localBox = boundsMesh.boundingBox,
    localBall = boundsMesh.boundingSphere;
  boundsMesh.morphTargetsRelative = false;
  boundsMesh.computeBoundingBox();
  boundsMesh.computeBoundingSphere();
  result[methods + "computeBoundingBox"] = [
    noReturnBox,
    emptyMesh.boundingBox!.isEmpty(),
    localBox === boundsMesh.boundingBox,
    firstBounds
  ];
  result[methods + "computeBoundingSphere"] = [
    noReturnSphere,
    emptyMesh.boundingSphere!.isEmpty(),
    localBall === boundsMesh.boundingSphere,
    readBounds()
  ];
  const transformed = new THREE.BufferGeometry();
  const vertexData = new THREE.Float32BufferAttribute([2, 1, 3, 6, 1, 3], 3);
  const normalData = new THREE.Float32BufferAttribute([1, 1, 0, 1, 1, 0], 3);
  const tangentData = new THREE.Float32BufferAttribute([1, 1, 0, -1, 1, 1, 0, 1], 4);
  transformed
    .setAttribute("position", vertexData)
    .setAttribute("normal", normalData)
    .setAttribute("tangent", tangentData);
  transformed.computeBoundingSphere();
  const readTransform = () => [
    vertexData.getX(0),
    vertexData.getY(0),
    vertexData.getZ(0),
    normalData.getX(0),
    normalData.getY(0),
    normalData.getZ(0),
    tangentData.getX(0),
    tangentData.getY(0),
    tangentData.getZ(0),
    tangentData.getW(0),
    vertexData.version,
    normalData.version,
    tangentData.version
  ];
  result[methods + "applyMatrix4"] = [
    transformed.applyMatrix4(new THREE.Matrix4().makeScale(2, 3, 4)) === transformed,
    readTransform(),
    transformed.boundingBox === null,
    transformed.boundingSphere!.center.toArray(),
    transformed.boundingSphere!.radius
  ];
  result[methods + "center"] = [
    transformed.center() === transformed,
    readTransform(),
    transformed.boundingBox!.min.toArray(),
    transformed.boundingSphere!.center.toArray()
  ];
  result[methods + "rotateX"] = [
    transformed.rotateX(0.4) === transformed,
    readTransform()
  ];
  result[methods + "rotateY"] = [
    transformed.rotateY(-0.7) === transformed,
    readTransform()
  ];
  result[methods + "rotateZ"] = [
    transformed.rotateZ(0.6) === transformed,
    readTransform()
  ];
  const packedRows = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([7, 1, 8, 2, 9, 3, 10, 4], 1).array,
    2
  );
  indexedMesh.setAttribute(
    "weight",
    new THREE.InterleavedBufferAttribute(packedRows, 1, 1)
  );
  const expanded = indexedMesh.toNonIndexed();
  expanded.getAttribute("position").setX(1, 5);
  result[methods + "toNonIndexed"] = [
    expanded.index === null,
    expanded.getAttribute("position").count,
    expanded.getAttribute("position").getY(4),
    indexedMesh.getAttribute("position").getX(1),
    expanded.getAttribute("weight").getX(5),
    expanded.morphAttributes.position![0].getY(1),
    expanded.morphTargetsRelative,
    expanded.groups[1].materialIndex
  ];
  const duplicate = indexedMesh.clone();
  duplicate.getAttribute("position").setX(1, 4);
  duplicate.getIndex()!.setX(1, 3);
  duplicate.morphAttributes.position![0].setY(1, 8);
  duplicate.groups[1].start = 0;
  const solid = new THREE.TetrahedronGeometry(2, 1);
  const clonedSolid = solid.clone();
  result[methods + "clone"] = [
    clonedSolid.type,
    clonedSolid.parameters.radius,
    clonedSolid.parameters !== solid.parameters,
    clonedSolid.getAttribute("position").count,
    duplicate.name,
    duplicate.uuid !== indexedMesh.uuid,
    duplicate.userData === indexedMesh.userData,
    duplicate.drawRange !== indexedMesh.drawRange,
    duplicate.drawRange.start,
    duplicate.morphTargetsRelative,
    duplicate.getAttribute("position").getX(1),
    indexedMesh.getAttribute("position").getX(1),
    indexedMesh.getIndex()!.getX(1),
    morph.getY(1),
    indexedMesh.groups[1].start
  ];
  next.addGroup(123, 456, 789);
  next.setAttribute("color", morph);
  const beforeCopy = next.uuid;
  result[methods + "copy"] = [
    next.copy(indexedMesh) === next,
    beforeCopy === next.uuid,
    next.hasAttribute("color"),
    next.groups.length,
    next.groups[1].materialIndex,
    next.getIndex() !== indexedMesh.getIndex(),
    next.morphAttributes.position![0].getY(1)
  ];
  const previousGroups = indexedMesh.groups;
  indexedMesh.clearGroups();
  result[methods + "clearGroups"] = [
    indexedMesh.groups.length,
    previousGroups.length,
    next.groups.length
  ];
  const events: any[] = [];
  const disposed = (e: any) => {
    events.push([e.type, e.target === indexedMesh]);
  };
  indexedMesh.addEventListener("dispose", disposed);
  indexedMesh.dispose();
  indexedMesh.removeEventListener("dispose", disposed);
  indexedMesh.dispose();
  result[methods + "dispose"] = events;
  const projectedRows = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([17, 1, 2, 3, 19, -2, 3, 5], 1).array,
    4
  );
  const projectedView = new THREE.InterleavedBufferAttribute(projectedRows, 3, 1);
  const projection = new THREE.Matrix4().set(
    1,
    0,
    0,
    1,
    0,
    1,
    0,
    -1,
    0,
    0,
    1,
    2,
    0,
    0,
    1,
    4
  );
  result["InterleavedBufferAttribute.prototype.applyMatrix4"].push(
    projectedView.applyMatrix4(projection) === projectedView,
    Array.from(projectedRows.array)
  );
  const normMesh = new THREE.BufferGeometry();
  normMesh.setAttribute(
    "position",
    new THREE.Float32BufferAttribute([0, 0, 0, 3, 0, 0, 0, 4, 0, 0, 0, 2, 1, 1, 1], 3)
  );
  normMesh.setIndex([0, 1, 2, 0, 3, 1, 4, 4, 4]);
  const noNormals = normMesh.computeVertexNormals() === undefined;
  const generated: any = normMesh.getAttribute("normal");
  const smooth = Array.from(generated.array);
  generated.setXYZ(0, 100, 200, 300);
  normMesh.computeVertexNormals();
  const flat = normMesh.toNonIndexed();
  flat.computeVertexNormals();
  result[methods + "computeVertexNormals"] = [
    noNormals,
    smooth,
    generated === normMesh.getAttribute("normal"),
    generated.version,
    Array.from(generated.array),
    Array.from(flat.getAttribute("normal").array),
    new THREE.BufferGeometry().computeVertexNormals() === undefined
  ];
  const normalRows = new THREE.InterleavedBuffer(
    new THREE.Float32BufferAttribute([23, 3, 4, 0, 29, 0, 0, 0], 1).array,
    4
  );
  const normalView = new THREE.InterleavedBufferAttribute(normalRows, 3, 1);
  const normalMesh = new THREE.BufferGeometry().setAttribute("normal", normalView);
  result[methods + "normalizeNormals"] = [
    normalMesh.normalizeNormals() === undefined,
    Array.from(normalRows.array),
    normalRows.version
  ];
  result[methods + "applyQuaternion"] = [
    transformed.applyQuaternion(new THREE.Quaternion(0.5, 0.5, 0.5, 0.5)) ===
      transformed,
    readTransform(),
    transformed.boundingBox!.max.toArray()
  ];
  result[methods + "lookAt"] = [
    transformed.lookAt(new THREE.Vector3(2, 3, 4)) === transformed,
    readTransform(),
    transformed.lookAt(new THREE.Vector3(0, 1, 0)) === transformed,
    readTransform()
  ];
  const tangentMesh = new THREE.BufferGeometry();
  const tangentUV = new THREE.Float32BufferAttribute([0, 0, 1, 0, 0, 1, 1, 1], 2);
  tangentMesh.setAttribute(
    "position",
    new THREE.Float32BufferAttribute([0, 0, 0, 2, 1, 0, -1, 2, 0, 2, 3, 0], 3)
  );
  tangentMesh.setAttribute("uv", tangentUV);
  tangentMesh.setIndex([0, 1, 2, 2, 1, 3]);
  tangentMesh.computeVertexNormals();
  const tangentVoid = tangentMesh.computeTangents() === undefined;
  const tangentOutput: any = tangentMesh.getAttribute("tangent");
  const smoothTangents = Array.from(tangentOutput.array);
  tangentUV.setXY(1, -1, 0);
  tangentMesh.addGroup(0, 3, 0);
  tangentOutput.setXYZW(3, 7, 8, 9, -1);
  tangentMesh.computeTangents();
  const mirrored = Array.from(tangentOutput.array);
  tangentUV.setXY(1, 0, 0);
  tangentMesh.computeTangents();
  result[methods + "computeTangents"] = [
    tangentVoid,
    tangentOutput === tangentMesh.getAttribute("tangent"),
    tangentOutput.itemSize,
    tangentOutput.version,
    smoothTangents,
    mirrored,
    Array.from(tangentOutput.array)
  ];
  const samples32 = new THREE.Float32BufferAttribute(
    [0.5, -2, 3, 7, 0, 1.25, -6, 4],
    4
  );
  const sourceRows: any = new THREE.InterleavedBuffer(samples32.array, 4).setUsage(
    THREE.DynamicDrawUsage
  );
  const repeatedRows: any = new THREE.InstancedInterleavedBuffer(
    new THREE.Int16BufferAttribute([-2, 3, 4, -7], 2).array,
    2,
    3
  );
  function inspectRows(label: string, src: any) {
    const copyContext: any = {},
      clone = src.clone(copyContext),
      peer = src.clone(copyContext);
    clone.array[0] = 12;
    result[label + ".prototype.clone"] = [
      clone.uuid !== src.uuid,
      clone.usage,
      clone.stride,
      Array.from(clone.array),
      src.array[0],
      peer.array[0],
      Object.keys(copyContext.arrayBuffers).length,
      clone.meshPerAttribute || 0
    ];
    const context: any = {},
      record = src.toJSON(context),
      again = src.toJSON(context);
    result[label + ".prototype.toJSON"] = [
      record.uuid === src.uuid,
      again.buffer === record.buffer,
      record.type,
      record.stride,
      record.meshPerAttribute || 0,
      record.isInstancedInterleavedBuffer === true,
      context.arrayBuffers[record.buffer]
    ];
  }
  inspectRows("InterleavedBuffer", sourceRows);
  inspectRows("InstancedInterleavedBuffer", repeatedRows);
  const coordView: any = new THREE.InterleavedBufferAttribute(sourceRows, 3, 0),
    weightView: any = new THREE.InterleavedBufferAttribute(sourceRows, 1, 3);
  const sharedCopy: any = {},
    coordClone = coordView.clone(sharedCopy),
    weightClone = weightView.clone(sharedCopy);
  coordClone.setX(0, 25);
  result["InterleavedBufferAttribute.prototype.clone"] = [
    coordClone.data === weightClone.data,
    weightClone.array[0],
    coordView.getX(0),
    weightClone.getX(1),
    weightClone.offset
  ];
  const archive: any = {},
    positionRecord = coordView.toJSON(archive),
    weightRecord = weightView.toJSON(archive);
  result["InterleavedBufferAttribute.prototype.toJSON"] = [
    positionRecord.isInterleavedBufferAttribute,
    positionRecord.data === sourceRows.uuid,
    positionRecord.data === weightRecord.data,
    weightRecord.offset,
    weightRecord.itemSize,
    weightRecord.normalized,
    Object.keys(archive.interleavedBuffers).length,
    Object.keys(archive.arrayBuffers).length
  ];
  const serial: any = new THREE.BufferGeometry();
  serial.uuid = "tri";
  serial.name = "tile";
  serial.userData = { group: 1 };
  serial.setIndex([0, 1, 2]);
  serial.setAttribute(
    "position",
    new THREE.Float32BufferAttribute([0, 0, 0, 2, 0, 0, 0, 2, 0], 3)
  );
  serial.addGroup(0, 3, 2);
  serial.morphAttributes.position = [
    new THREE.Float32BufferAttribute([1, 0, 0, 0, 2, 0, 0, 0, 1], 3)
  ];
  serial.morphTargetsRelative = true;
  const meshRecord = serial.toJSON();
  serial.groups[0].count = 0;
  serial.getAttribute("position").setX(0, 8);
  result["BufferGeometry.prototype.toJSON"] = meshRecord;
  const serialInstances: any = new THREE.InstancedBufferGeometry();
  serialInstances.uuid = "instances";
  serialInstances.instanceCount = 4;
  serialInstances.setAttribute(
    "weight",
    new THREE.InstancedBufferAttribute(
      new THREE.Uint8BufferAttribute([2, 4], 1).array,
      1,
      true,
      2
    )
  );
  result["InstancedBufferGeometry.prototype.toJSON"] = serialInstances.toJSON();
  return result;
}
