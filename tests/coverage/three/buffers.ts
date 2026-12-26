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
  return result;
}
