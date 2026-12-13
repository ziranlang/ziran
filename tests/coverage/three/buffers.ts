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
  return result;
}
