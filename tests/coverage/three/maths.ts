import * as THREE from "three";

export function maths() {
  const result: any = {};
  const math = THREE.MathUtils;
  result.MathUtils = [
    math.clamp(-3, -1, 2),
    math.euclideanModulo(-19, 7),
    math.mapLinear(5, 2, 8, 0, 100),
    math.pingpong(-7, 5),
    math.smootherstep(0.5, 0, 1),
    math.ceilPowerOfTwo(57),
    math.isPowerOfTwo(512)
  ];
  const m2 = new THREE.Matrix2().set(1, 2, 3, 4);
  result.Matrix2 = [m2.elements.slice(), m2.fromArray([0, 9, 8, 7, 6], 1).elements];
  const m3 = new THREE.Matrix3().set(1, 2, 3, 0, 1, 4, 0, 0, 1);
  result.Matrix3 = [
    m3.determinant(),
    m3.clone().invert().toArray(),
    new THREE.Vector2(5, 6).applyMatrix3(m3).toArray()
  ];
  const m4 = new THREE.Matrix4()
    .makeTranslation(4, 5, 6)
    .multiply(new THREE.Matrix4().makeScale(2, 4, 8));
  result.Matrix4 = [
    m4.determinant(),
    new THREE.Vector3(2, 3, 4).applyMatrix4(m4).toArray(),
    m4.clone().invert().multiply(m4).toArray()
  ];
  const v = new THREE.Vector4(1, 2, 3).applyMatrix4(m4);
  result.Vector4 = [
    v.toArray(),
    v.dot(new THREE.Vector4(1, -1, 2, 0)),
    v.clone().multiplyScalar(2).lengthSq()
  ];
  const s = new THREE.Spherical().setFromVector3(new THREE.Vector3(3, 0, 4));
  result.Spherical = [
    s.radius,
    Math.round(s.phi * 1e6),
    Math.round(s.theta * 1e6),
    Math.round(s.clone().set(3, 0, 2).makeSafe().phi * 1e6)
  ];
  const c = new THREE.Cylindrical().setFromCartesianCoords(-3, 8, 4);
  result.Cylindrical = [c.radius, c.y, Math.round(c.theta * 1e6)];
  const e = new THREE.Euler(1, 2, 3, "ZYX");
  const other = e.clone().set(0.2, 0.4, 0.6);
  result.Euler = [other.toArray(), e.toArray()];
  const q = new THREE.Quaternion()
    .setFromEuler(other)
    .multiply(
      new THREE.Quaternion().setFromAxisAngle(new THREE.Vector3(0, 1, 0), 0.25)
    );
  result.Quaternion = [
    Math.round(q.x * 1e6),
    Math.round(q.y * 1e6),
    Math.round(q.z * 1e6),
    Math.round(q.w * 1e6),
    Math.round(q.clone().conjugate().dot(q) * 1e6)
  ];
  // The export probes above check combinations of operations. Exercise each
  // member below separately, using fresh receivers for mutating calls.
  result["MathUtils.clamp"] = [
    math.clamp(-8, -4, 3),
    math.clamp(2, -4, 3),
    math.clamp(7, -4, 3)
  ];
  result["MathUtils.euclideanModulo"] = [
    math.euclideanModulo(-17, 5),
    math.euclideanModulo(10, 5)
  ];
  result["MathUtils.mapLinear"] = math.mapLinear(12, 2, 10, 4, -4);
  result["MathUtils.inverseLerp"] = [
    math.inverseLerp(4, 4, 8),
    math.inverseLerp(4, -4, 2)
  ];
  result["MathUtils.lerp"] = [math.lerp(-8, 12, 0.25), math.lerp(2, 6, 1.5)];
  result["MathUtils.damp"] = [
    math.damp(5, 9, 3, 0),
    Math.round(math.damp(5, 9, 3, 0.5) * 1e9)
  ];
  result["MathUtils.pingpong"] = [math.pingpong(-3.25), math.pingpong(7, 3)];
  result["MathUtils.smoothstep"] = [
    math.smoothstep(-2, 0, 4),
    math.smoothstep(1, 0, 4),
    math.smoothstep(6, 0, 4)
  ];
  result["MathUtils.smootherstep"] = [
    math.smootherstep(-2, 0, 4),
    math.smootherstep(1, 0, 4),
    math.smootherstep(6, 0, 4)
  ];
  result["MathUtils.degToRad"] = Math.round(math.degToRad(-225) * 1e9);
  result["MathUtils.radToDeg"] = math.radToDeg(Math.PI / 4);
  result["MathUtils.DEG2RAD"] = Math.round(math.DEG2RAD * 1e12);
  result["MathUtils.RAD2DEG"] = Math.round(math.RAD2DEG * 1e12);
  result["MathUtils.isPowerOfTwo"] = [
    math.isPowerOfTwo(0),
    math.isPowerOfTwo(16),
    math.isPowerOfTwo(17)
  ];
  result["MathUtils.ceilPowerOfTwo"] = [
    math.ceilPowerOfTwo(32),
    math.ceilPowerOfTwo(33)
  ];
  result["MathUtils.floorPowerOfTwo"] = [
    math.floorPowerOfTwo(31),
    math.floorPowerOfTwo(32)
  ];

  // JSON serializes -0 as 0. Preserve the sign in these observations before
  // either implementation crosses the JSON boundary.
  function signed(values: number[]) {
    return values.map((n: number) => (n === 0 && 1 / n < 0 ? "-0" : n));
  }
  const formats = [
    new THREE.Int8BufferAttribute([0], 1).array,
    new THREE.Uint8BufferAttribute([0], 1).array,
    new THREE.Int16BufferAttribute([0], 1).array,
    new THREE.Uint16BufferAttribute([0], 1).array,
    new THREE.Int32BufferAttribute([0], 1).array,
    new THREE.Uint32BufferAttribute([0], 1).array,
    new THREE.Float32BufferAttribute([0], 1).array
  ];
  result["MathUtils.normalize"] = formats.map((array: any) =>
    signed([-1, -0.5, -0.001, 0, 0.5, 1].map((x) => math.normalize(x, array)))
  );
  result["MathUtils.denormalize"] = formats.map((array: any) =>
    [-2147483648, -32768, -128, 0, 63, 255, 65535, 2147483647].map((x) =>
      math.denormalize(x, array)
    )
  );
  result["MathUtils.seededRandom"] = [0, -83, 4294967295, 0].map((seed) => [
    math.seededRandom(seed),
    math.seededRandom(),
    math.seededRandom()
  ]);
  function validId(id: string) {
    if (id.length !== 36 || id[14] !== "4" || "89ab".indexOf(id[19]) < 0) {
      return false;
    }
    for (let i = 0; i < 36; i++) {
      if (i === 8 || i === 13 || i === 18 || i === 23) {
        if (id[i] !== "-") {
          return false;
        }
      } else if ("0123456789abcdef".indexOf(id[i]) < 0) {
        return false;
      }
    }
    return true;
  }
  const id1 = math.generateUUID(),
    id2 = math.generateUUID();
  result["MathUtils.generateUUID"] = [validId(id1), validId(id2), id1 !== id2];
  let integers = true,
    floats = true,
    spreads = true;
  const ints: number[] = [],
    values: number[] = [],
    offsets: number[] = [];
  for (let i = 0; i < 32; i++) {
    const integer = math.randInt(-17, 23),
      value = math.randFloat(-4, -1),
      offset = math.randFloatSpread(5);
    integers =
      integers && integer >= -17 && integer <= 23 && Math.floor(integer) === integer;
    floats = floats && value >= -4 && value < -1;
    spreads = spreads && offset > -2.5 && offset <= 2.5;
    ints.push(integer);
    values.push(value);
    offsets.push(offset);
  }
  result["MathUtils.randInt"] = [
    integers,
    math.randInt(11, 11),
    ints.some((v) => v !== ints[0])
  ];
  result["MathUtils.randFloat"] = [
    floats,
    math.randFloat(1.25, 1.25),
    values.some((v) => v !== values[0])
  ];
  result["MathUtils.randFloatSpread"] = [
    spreads,
    Math.abs(math.randFloatSpread(0)),
    offsets.some((v) => v !== offsets[0])
  ];
  // Random streams differ across hosts. Compare the range, unit length,
  // mutation and variation of each coordinate over repeated draws.
  function sampleVectors(target: any, direction: boolean, rotation = false) {
    const initial = target.toArray();
    const changed = initial.map(() => false);
    let inRange = true,
      returned = true;
    for (let i = 0; i < 16; i++) {
      const sampled =
        direction && !rotation ? target.randomDirection() : target.random();
      returned = returned && sampled === target;
      const row = target.toArray();
      let square = 0;
      for (let j = 0; j < row.length; j++) {
        const value = row[j];
        if (i === 0) {
          initial[j] = value;
        }
        if (initial[j] !== value) {
          changed[j] = true;
        }
        if (!direction) {
          inRange = inRange && value >= 0 && value < 1;
        }
        square += value * value;
      }
      if (direction) {
        inRange = inRange && Math.abs(1 - square) < 1e-12;
      }
    }
    return [returned, inRange, changed];
  }
  result["Quaternion.prototype.random"] = sampleVectors(
    new THREE.Quaternion(),
    true,
    true
  );
  function vectorMembers(type: string, a: any, b: any) {
    const key = type + ".prototype.";
    result[type + ".instance.x"] = [a.x, b.x];
    result[type + ".instance.y"] = [a.y, b.y];
    result[key + "setScalar"] = a.clone().setScalar(-3).toArray();
    result[key + "copy"] = a.clone().copy(b).toArray();
    const twin = a.clone();
    twin.setScalar(9);
    result[key + "clone"] = [twin.toArray(), a.toArray()];
    result[key + "add"] = a.clone().add(b).toArray();
    result[key + "sub"] = a.clone().sub(b).toArray();
    result[key + "multiplyScalar"] = signed(a.clone().multiplyScalar(-2).toArray());
    result[key + "divideScalar"] = a.clone().divideScalar(4).toArray();
    result[key + "dot"] = a.dot(b);
    result[key + "length"] = a.length();
    result[key + "lengthSq"] = b.lengthSq();
    result[key + "lerp"] = a.clone().lerp(b, 0.25).toArray();
    result[key + "normalize"] = [
      a.clone().normalize().toArray(),
      a.clone().setScalar(0).normalize().toArray()
    ];
    result[key + "equals"] = [a.equals(b), a.equals(a.clone())];
    result[key + "toArray"] = a.toArray([13], 1);
    result[key + "fromArray"] = a.clone().fromArray([33, 9, 8, 7, 6], 1).toArray();
    result[key + "random"] = sampleVectors(a.clone(), false);
    const count = a.toArray().length;
    const fractions = a.clone().fromArray([-1.5, -0.125, 1.75, 2.5]);
    const divisor = a.clone().fromArray([2, -4, 4, -8]);
    const lower = a.clone().fromArray([-1, -2, -3, -4]);
    const upper = a.clone().fromArray([1, 2, 3, 4]);
    const origin = a.clone().setScalar(0);
    result[key + "addScalar"] = fractions.clone().addScalar(0.5).toArray();
    result[key + "subScalar"] = fractions.clone().subScalar(1.5).toArray();
    result[key + "addScaledVector"] = fractions
      .clone()
      .addScaledVector(divisor, -0.25)
      .toArray();
    result[key + "multiply"] = fractions.clone().multiply(divisor).toArray();
    result[key + "divide"] = fractions.clone().divide(divisor).toArray();
    const out = divisor.clone();
    result[key + "addVectors"] = [
      out.addVectors(fractions, out) === out,
      out.toArray()
    ];
    result[key + "subVectors"] = [
      out.subVectors(fractions, out) === out,
      out.toArray()
    ];
    result[key + "lerpVectors"] = [
      out.lerpVectors(out, fractions, 0.125) === out,
      out.toArray()
    ];
    const negativeZero = origin.clone().negate();
    result[key + "max"] = [
      a.clone().max(b).toArray(),
      signed(origin.clone().max(negativeZero).toArray())
    ];
    result[key + "min"] = [
      a.clone().min(b).toArray(),
      signed(negativeZero.clone().min(origin).toArray())
    ];
    result[key + "clamp"] = divisor.clone().clamp(lower, upper).toArray();
    result[key + "clampScalar"] = fractions.clone().clampScalar(-1, 1).toArray();
    result[key + "clampLength"] = [
      a.clone().clampLength(0.5, 1).toArray(),
      origin.clone().clampLength(2, 4).toArray(),
      a.clone().clampLength(16, 24).toArray()
    ];
    result[key + "setLength"] = [
      a.clone().setLength(7).toArray(),
      origin.clone().setLength(5).toArray()
    ];
    result[key + "manhattanLength"] = fractions.manhattanLength();
    if (count !== 4) {
      result[key + "manhattanDistanceTo"] = fractions.manhattanDistanceTo(divisor);
      result[key + "angleTo"] = [
        Math.round(a.angleTo(b) * 1e9),
        Math.round(a.angleTo(origin) * 1e9),
        a.angleTo(a)
      ];
    }
    for (const name of ["floor", "ceil", "round", "roundToZero", "negate"]) {
      const target = fractions.clone();
      result[key + name] = [target[name]() === target, signed(target.toArray())];
    }
    const read: number[] = [];
    const setters = ["setX", "setY", "setZ", "setW"];
    const write = a.clone();
    for (let j = 0; j < count; j++) {
      const method = setters[j];
      result[key + method] = [write[method](10 + j) === write, write.toArray()];
      read.push(fractions.getComponent(j));
      write.setComponent(j, -10 - j);
    }
    let badRead = false,
      badWrite = false;
    try {
      write.getComponent(count);
    } catch {
      badRead = true;
    }
    try {
      write.setComponent(-1, 99);
    } catch {
      badWrite = true;
    }
    let fractionalIndex = false;
    try {
      write.getComponent(0.5);
    } catch {
      fractionalIndex = true;
    }
    result[key + "getComponent"] = [read, badRead, fractionalIndex];
    result[key + "setComponent"] = [write.toArray(), badWrite];
    if (count !== 3) {
      const w = write.width,
        h = write.height;
      write.width = 88;
      result[key + "width"] = [w, write.toArray()];
      write.height = 99;
      result[key + "height"] = [h, write.toArray()];
    }
    const row = new THREE.Float32BufferAttribute([1, 2, 3, 4, -5, 6, -7, 8], 4);
    const compressed = new THREE.Int8BufferAttribute([-127, 0, 127, -128], 4, true);
    result[key + "fromBufferAttribute"] = [
      write.fromBufferAttribute(row, 1) === write,
      write.toArray(),
      write.fromBufferAttribute(compressed, 0).toArray()
    ];
  }
  const a2 = new THREE.Vector2(-4, 0),
    b2 = new THREE.Vector2(-1, 4);
  vectorMembers("Vector2", a2, b2);
  result["Vector2.prototype.isVector2"] = a2.isVector2;
  result["Vector2.prototype.set"] = a2.clone().set(-3, 8).toArray();
  result["Vector2.prototype.cross"] = a2.cross(b2);
  result["Vector2.prototype.distanceTo"] = a2.distanceTo(b2);
  result["Vector2.prototype.distanceToSquared"] = a2.distanceToSquared(b2);
  result["Vector2.prototype.applyMatrix3"] = a2.clone().applyMatrix3(m3).toArray();
  result["Vector2.prototype.angle"] = [a2, b2, new THREE.Vector2(0, -1)].map((v) =>
    Math.round(v.angle() * 1e9)
  );
  result["Vector2.prototype.rotateAround"] = a2
    .clone()
    .rotateAround(b2, Math.PI / 3)
    .toArray()
    .map((n) => Math.round(n * 1e9));
  const a3 = new THREE.Vector3(0, 0, -8),
    b3 = new THREE.Vector3(2, 3, -2);
  vectorMembers("Vector3", a3, b3);
  result["Vector3.prototype.isVector3"] = a3.isVector3;
  result["Vector3.instance.z"] = [a3.z, b3.z];
  result["Vector3.prototype.set"] = a3.clone().set(-3, 8, 12).toArray();
  result["Vector3.prototype.cross"] = a3.clone().cross(b3).toArray();
  result["Vector3.prototype.distanceTo"] = a3.distanceTo(b3);
  result["Vector3.prototype.distanceToSquared"] = a3.distanceToSquared(b3);
  result["Vector3.prototype.applyMatrix4"] = b3.clone().applyMatrix4(m4).toArray();
  const combinedVector = new THREE.Vector3(3, 2, -4);
  result["Vector3.prototype.multiplyVectors"] = combinedVector
    .multiplyVectors(b3, combinedVector)
    .toArray();
  result["Vector3.prototype.crossVectors"] = combinedVector
    .crossVectors(combinedVector, b3)
    .toArray();
  result["Vector3.prototype.setFromColor"] = combinedVector
    .setFromColor(new THREE.Color(0.25, 0.5, 0.75))
    .toArray();
  result["Vector3.prototype.setFromEuler"] = combinedVector
    .setFromEuler(new THREE.Euler(0.25, 0.5, 0.75, "XYZ"))
    .toArray();
  result["Vector3.prototype.setFromMatrix3Column"] = combinedVector
    .setFromMatrix3Column(m3, 1)
    .toArray();
  result["Vector3.prototype.setFromMatrixColumn"] = combinedVector
    .setFromMatrixColumn(m4, 2)
    .toArray();
  result["Vector3.prototype.setFromMatrixPosition"] = combinedVector
    .setFromMatrixPosition(m4)
    .toArray();
  result["Vector3.prototype.setFromMatrixScale"] = combinedVector
    .setFromMatrixScale(m4)
    .toArray();
  result["Vector3.prototype.applyMatrix3"] = b3.clone().applyMatrix3(m3).toArray();
  const unitVector = (vec: any) =>
    vec.toArray().map((n: number) => Math.round(n * 1e9) + 0);
  result["Vector3.prototype.applyNormalMatrix"] = unitVector(
    b3.clone().applyNormalMatrix(m3)
  );
  result["Vector3.prototype.transformDirection"] = unitVector(
    b3.clone().transformDirection(m4)
  );
  result["Vector3.prototype.projectOnVector"] = [
    b3.clone().projectOnVector(a3).toArray(),
    b3.clone().projectOnVector(new THREE.Vector3()).toArray()
  ];
  const axis = new THREE.Vector3(0, 1, 0);
  result["Vector3.prototype.randomDirection"] = sampleVectors(b3.clone(), true);
  result["Vector3.prototype.applyAxisAngle"] = unitVector(
    b3.clone().applyAxisAngle(axis, -1.25)
  );
  result["Vector3.prototype.applyEuler"] = [
    "XYZ",
    "YZX",
    "ZXY",
    "XZY",
    "YXZ",
    "ZYX"
  ].map((order) =>
    unitVector(b3.clone().applyEuler(new THREE.Euler(0.2, -0.4, 0.6, order as any)))
  );
  result["Vector3.prototype.applyQuaternion"] = unitVector(
    b3.clone().applyQuaternion(q)
  );
  const projected = [],
    restored = [];
  for (const camera of [
    new THREE.OrthographicCamera(-2, 4, 5, -3, 0.1, 20),
    new THREE.PerspectiveCamera(60, 1.5, 0.1, 30)
  ]) {
    camera.position.set(1, -1, 3);
    camera.updateMatrixWorld();
    const point = b3.clone();
    projected.push([point.project(camera) === point, unitVector(point)]);
    restored.push([point.unproject(camera) === point, unitVector(point)]);
  }
  result["Vector3.prototype.project"] = projected;
  result["Vector3.prototype.unproject"] = restored;
  result["Vector3.prototype.projectOnPlane"] = b3
    .clone()
    .projectOnPlane(axis)
    .toArray();
  result["Vector3.prototype.reflect"] = b3.clone().reflect(axis).toArray();
  const sp = new THREE.Spherical(3, 0.75, -1);
  const cyl = new THREE.Cylindrical(1.25, 2.5, -3);
  result["Vector3.prototype.setFromSpherical"] = unitVector(
    combinedVector.setFromSpherical(sp)
  );
  result["Vector3.prototype.setFromSphericalCoords"] = unitVector(
    combinedVector.setFromSphericalCoords(5, 1.25, 2)
  );
  result["Vector3.prototype.setFromCylindrical"] = unitVector(
    combinedVector.setFromCylindrical(cyl)
  );
  result["Vector3.prototype.setFromCylindricalCoords"] = unitVector(
    combinedVector.setFromCylindricalCoords(5, 1.25, 2)
  );
  const a4 = new THREE.Vector4(-1, 1, -1, 1),
    b4 = new THREE.Vector4(5, 2, -2, 3);
  vectorMembers("Vector4", a4, b4);
  result["Vector4.prototype.isVector4"] = a4.isVector4;
  result["Vector4.instance.z"] = [a4.z, b4.z];
  result["Vector4.instance.w"] = [a4.w, b4.w];
  result["Vector4.prototype.set"] = a4.clone().set(-3, 8, 12, 2).toArray();
  result["Vector4.prototype.setFromMatrixPosition"] = a4
    .clone()
    .setFromMatrixPosition(m4)
    .toArray();
  result["Vector4.prototype.applyMatrix4"] = b4.clone().applyMatrix4(m4).toArray();
  // Chains must retain the concrete receiver type across the compiled library boundary.
  result["Vector2.prototype.addScalar"].push(
    new THREE.Vector2(0, 2).addScalar(3).rotateAround(new THREE.Vector2(), 0).width
  );
  result["Vector3.prototype.clampScalar"].push(
    new THREE.Vector3(1, 2, 3).clampScalar(-2, 2).setZ(5).z
  );
  result["Vector4.prototype.round"].push(
    new THREE.Vector4(4, 3, 2, 1).round().setW(-2).w
  );
  result["Vector4.prototype.setAxisAngleFromQuaternion"] = [
    new THREE.Quaternion(),
    q,
    new THREE.Quaternion().setFromAxisAngle(axis, 0.00001)
  ].map((rot) => unitVector(a4.clone().setAxisAngleFromQuaternion(rot)));
  result["Vector4.prototype.setAxisAngleFromRotationMatrix"] = [
    new THREE.Matrix4(),
    new THREE.Matrix4().makeRotationZ(-1.25),
    new THREE.Matrix4().makeRotationX(Math.PI),
    new THREE.Matrix4().makeRotationY(Math.PI),
    new THREE.Matrix4().makeRotationZ(Math.PI),
    new THREE.Matrix4().set(0, 1, 0, 0, 1, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1)
  ].map((m) => unitVector(a4.clone().setAxisAngleFromRotationMatrix(m)));
  const two = new THREE.Matrix2().set(-1, 2, 3, 4);
  result["Matrix2.prototype.set"] = two.elements.slice();
  result["Matrix2.instance.elements"] = new THREE.Matrix2().elements.slice();
  result["Matrix2.prototype.identity"] = two.identity().elements.slice();
  result["Matrix2.prototype.fromArray"] = two
    .fromArray([8, 5, 3, 2, 1], 1)
    .elements.slice();

  function matrixMembers(type: string, a: any, b: any) {
    const key = type + ".prototype.";
    result[type + ".instance.elements"] = a.elements.slice();
    const twin = a.clone();
    result[key + "identity"] = twin.identity().toArray();
    result[key + "clone"] = [twin.toArray(), a.toArray()];
    result[key + "copy"] = twin.copy(b).toArray();
    result[key + "toArray"] = a.toArray([-9], 1);
    result[key + "fromArray"] = a
      .clone()
      .fromArray(b.toArray([-9], 1), 1)
      .toArray();
    result[key + "multiply"] = a.clone().multiply(b).toArray();
    result[key + "premultiply"] = a.clone().premultiply(b).toArray();
    const square = a.clone();
    result[key + "multiplyMatrices"] = [
      twin.multiplyMatrices(a, b).toArray(),
      square.multiplyMatrices(square, square).toArray()
    ];
    result[key + "multiplyScalar"] = signed(a.clone().multiplyScalar(-2).toArray());
    result[key + "transpose"] = a.clone().transpose().toArray();
    result[key + "determinant"] = b.determinant();
    result[key + "invert"] = [
      signed(a.clone().invert().toArray()),
      signed(b.clone().multiplyScalar(0).invert().toArray())
    ];
  }
  const shift3 = new THREE.Matrix3().makeTranslation(4, -6);
  const scale3 = new THREE.Matrix3().makeScale(-2, 4);
  matrixMembers("Matrix3", shift3, scale3);
  const dense = new THREE.Matrix3().set(2, 1, 1, 1, 3, 2, 1, 0, 1);
  const storage = dense.elements;
  const inverse = dense.invert();
  result["Matrix3.prototype.invert"].push(
    inverse === dense,
    inverse.elements === storage,
    signed(storage),
    signed(new THREE.Matrix3().set(1, 2, 3, 2, 4, 6, 5, 7, 9).invert().toArray())
  );
  result["Matrix3.prototype.isMatrix3"] = m3.isMatrix3;
  result["Matrix3.prototype.set"] = new THREE.Matrix3()
    .set(3, 2, 1, 4, 6, 5, -1, 0, 1)
    .toArray();
  result["Matrix3.prototype.makeTranslation"] = shift3.toArray();
  result["Matrix3.prototype.makeScale"] = scale3.toArray();
  const shift4 = new THREE.Matrix4().makeTranslation(4, -6, 3);
  const scale4 = new THREE.Matrix4().makeScale(-2, 4, 8);
  matrixMembers("Matrix4", shift4, scale4);
  result["Matrix4.prototype.isMatrix4"] = m4.isMatrix4;
  result["Matrix4.prototype.set"] = new THREE.Matrix4()
    .set(3, 2, 1, 4, 6, 5, -1, 0, 1, 3, 0, 7, 0, 0, 0, 1)
    .toArray();
  result["Matrix4.prototype.makeTranslation"] = shift4.toArray();
  result["Matrix4.prototype.makeScale"] = scale4.toArray();
  // Trigonometric functions can differ at the last bit between libm and V8.
  function angles(values: number[]) {
    return values.map((value: number) => Math.round(value * 1e9) + 0);
  }
  result["Matrix3.prototype.makeRotation"] = angles(
    new THREE.Matrix3().makeRotation(-0.75).toArray()
  );
  result["Matrix4.prototype.makeRotationX"] = angles(
    new THREE.Matrix4().makeRotationX(0.25).toArray()
  );
  result["Matrix4.prototype.makeRotationY"] = angles(
    new THREE.Matrix4().makeRotationY(-1).toArray()
  );
  result["Matrix4.prototype.makeRotationZ"] = angles(
    new THREE.Matrix4().makeRotationZ(2).toArray()
  );
  // Non-symmetric inputs expose swapped rows and columns. Keep translations
  // and nonuniform scales in the source when extracting a normal matrix.
  const affine = new THREE.Matrix4().set(
    2,
    1,
    0,
    7,
    0,
    4,
    1,
    -6,
    0,
    0,
    8,
    3,
    0,
    0,
    0,
    1
  );
  const block3 = new THREE.Matrix3().setFromMatrix4(affine);
  const basisX = new THREE.Vector3(),
    basisY = new THREE.Vector3(),
    basisZ = new THREE.Vector3();
  result["Matrix3.prototype.setFromMatrix4"] = block3.toArray();
  result["Matrix3.prototype.extractBasis"] = [
    block3.extractBasis(basisX, basisY, basisZ) === block3,
    basisX.toArray(),
    basisY.toArray(),
    basisZ.toArray()
  ];
  result["Matrix3.prototype.getNormalMatrix"] = [
    signed(new THREE.Matrix3().getNormalMatrix(affine).toArray()),
    signed(
      new THREE.Matrix3()
        .getNormalMatrix(new THREE.Matrix4().makeScale(1, 0, 3))
        .toArray()
    )
  ];
  const entries: number[] = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10];
  result["Matrix3.prototype.transposeIntoArray"] = [
    block3.transposeIntoArray(entries) === block3,
    entries,
    block3.toArray()
  ];
  result["Matrix3.prototype.equals"] = [
    block3.equals(block3.clone()),
    block3.equals(block3.clone().transpose())
  ];
  result["Matrix3.prototype.setUvTransform"] = angles(
    new THREE.Matrix3().setUvTransform(0.5, 0.125, 2, -3, 0.2, 0.75, -0.25).toArray()
  );
  result["Matrix3.prototype.scale"] = shift3.clone().scale(3, -2).toArray();
  result["Matrix3.prototype.rotate"] = angles(shift3.clone().rotate(0.4).toArray());
  result["Matrix3.prototype.translate"] = scale3.clone().translate(-2, 5).toArray();
  result["Matrix4.prototype.setFromMatrix3"] = shift4
    .clone()
    .setFromMatrix3(block3)
    .toArray();
  result["Matrix4.prototype.copyPosition"] = scale4
    .clone()
    .copyPosition(affine)
    .toArray();
  const positioned = scale4.clone();
  result["Matrix4.prototype.setPosition"] = [
    positioned.setPosition(2, 5, 8).toArray(),
    positioned.setPosition(b3).toArray()
  ];
  result["Matrix4.prototype.equals"] = [
    affine.equals(affine.clone()),
    affine.equals(affine.clone().setPosition(2, 3, -1))
  ];
  result["Matrix4.prototype.extractBasis"] = [
    affine.extractBasis(basisX, basisY, basisZ) === affine,
    basisX.toArray(),
    basisY.toArray(),
    basisZ.toArray()
  ];
  result["Matrix4.prototype.makeBasis"] = shift4
    .clone()
    .makeBasis(basisZ, basisX, basisY)
    .toArray();
  result["Matrix4.prototype.scale"] = signed(
    affine
      .clone()
      .scale(new THREE.Vector3(-2, 3, 0))
      .toArray()
  );
  result["Matrix4.prototype.getMaxScaleOnAxis"] = [
    affine.getMaxScaleOnAxis(),
    scale4.getMaxScaleOnAxis()
  ];
  result["Matrix4.prototype.makeShear"] = affine
    .clone()
    .makeShear(1, 2, 3, 4, 5, 6)
    .toArray();
  const rotation = shift4
    .clone()
    .multiply(new THREE.Matrix4().makeRotationY(0.25))
    .scale(new THREE.Vector3(2, 4, 8));
  result["Matrix4.prototype.extractRotation"] = [
    angles(scale4.clone().extractRotation(rotation).toArray()),
    angles(rotation.extractRotation(rotation).toArray())
  ];
  const facing = affine.clone();
  const origin = new THREE.Vector3();
  const yUp = new THREE.Vector3(0, 1, 0);
  const zUp = new THREE.Vector3(0, 0, 1);
  result["Matrix4.prototype.lookAt"] = [
    facing.lookAt(new THREE.Vector3(3, 4, 6), new THREE.Vector3(-1, 1, 6), yUp) ===
      facing,
    signed(facing.toArray()),
    signed(facing.lookAt(origin, origin, yUp).toArray()),
    signed(facing.lookAt(yUp, origin, yUp).toArray()),
    signed(facing.lookAt(zUp, origin, zUp).toArray())
  ];
  function projectionCases(method: string) {
    const projection: any = affine.clone();
    const values = projection.elements;
    const cases: any[] = [
      projection[method](-2, 4, 3, -1, 0.5, 100) === projection,
      signed(projection.toArray())
    ];
    for (const system of [THREE.WebGLCoordinateSystem, THREE.WebGPUCoordinateSystem]) {
      for (const reverse of [false, true]) {
        cases.push(
          signed(projection[method](-4, 4, 5, -5, 2, 12, system, reverse).toArray())
        );
      }
    }
    try {
      projection[method](-1, 1, 1, -1, 1, 10, 1234);
    } catch (error: any) {
      cases.push(typeof error === "string" ? error : error.message);
    }
    cases.push(projection.elements === values, signed(projection.toArray()));
    return cases;
  }
  result["Matrix4.prototype.makeOrthographic"] = projectionCases("makeOrthographic");
  result["Matrix4.prototype.makePerspective"] = projectionCases("makePerspective");
  const ea = new THREE.Euler(1, -2, 3, "ZYX");
  result["Euler.instance.isEuler"] = ea.isEuler;
  result["Euler.DEFAULT_ORDER"] = [THREE.Euler.DEFAULT_ORDER, new THREE.Euler().order];
  result["Euler.prototype.equals"] = [
    ea.equals(ea.clone()),
    ea.equals(new THREE.Euler(1, -2, 3)),
    ea.equals(new THREE.Euler(2, -2, 3, "ZYX"))
  ];
  const orient = ea.clone(),
    basis = new THREE.Vector3(3, 2, 1);
  result["Euler.prototype.setFromVector3"] = [
    orient.setFromVector3(basis) === orient,
    orient.toArray(),
    orient.setFromVector3(basis, "YZX").toArray()
  ];
  result["Euler.prototype.x"] = ea.x;
  result["Euler.prototype.y"] = ea.y;
  result["Euler.prototype.z"] = ea.z;
  result["Euler.prototype.order"] = ea.order;
  result["Euler.prototype.set"] = ea.clone().set(7, 8, 9).toArray();
  result["Euler.prototype.toArray"] = ea.toArray();
  result["Euler.prototype.fromArray"] = ea
    .clone()
    .fromArray([1, 4, 3, "YZX"])
    .toArray();
  result["Euler.prototype.copy"] = new THREE.Euler().copy(ea).toArray();
  const rotated = ea.clone();
  rotated.x = 4;
  result["Euler.prototype.clone"] = [rotated.toArray(), ea.toArray()];

  const qa = new THREE.Quaternion(1, -1, 1, 1),
    qb = new THREE.Quaternion(0, 1, 0, 0);
  result["Quaternion.instance.isQuaternion"] = qa.isQuaternion;
  result["Quaternion.prototype.equals"] = [
    qa.equals(qa.clone()),
    qa.equals(qb),
    qa.equals(new THREE.Quaternion(1, -1, 1, 0))
  ];
  const sourceQuat = new THREE.Float32BufferAttribute(
    [1, 0, 0, 0, 0.25, 0.5, -0.5, -0.25],
    4
  );
  const fromBuffer = new THREE.Quaternion();
  result["Quaternion.prototype.fromBufferAttribute"] = [
    fromBuffer.fromBufferAttribute(sourceQuat, 1) === fromBuffer,
    fromBuffer.toArray()
  ];
  result["Quaternion.prototype.toJSON"] = fromBuffer.toJSON();
  const product = qa.clone();
  result["Quaternion.prototype.multiplyQuaternions"] = [
    product.multiplyQuaternions(qb, product) === product,
    product.toArray(),
    product.multiplyQuaternions(product, fromBuffer).toArray()
  ];
  const packedQuat = [99, 1, -1, 1, 1, 0, 1, 0, 0, -99];
  result["Quaternion.multiplyQuaternionsFlat"] = [
    THREE.Quaternion.multiplyQuaternionsFlat(
      packedQuat,
      3,
      packedQuat,
      1,
      packedQuat,
      5
    ) === packedQuat,
    packedQuat
  ];
  const originQuat = new THREE.Quaternion();
  const endQuat = new THREE.Quaternion(0, 0.6, 0, -0.8);
  const antipode = new THREE.Quaternion(0, 0, 0, -1);
  result["Quaternion.prototype.angleTo"] = angles([
    originQuat.angleTo(antipode),
    originQuat.angleTo(endQuat),
    originQuat.angleTo(qb)
  ]);
  result["Quaternion.prototype.slerp"] = [0, 0.25, 0.5, 1].map((fraction) =>
    angles(originQuat.clone().slerp(endQuat, fraction).toArray())
  );
  const interpolated = new THREE.Quaternion();
  result["Quaternion.prototype.slerpQuaternions"] = [
    interpolated.slerpQuaternions(endQuat, qb, 0.3) === interpolated,
    angles(interpolated.toArray()),
    interpolated.slerpQuaternions(originQuat, antipode, 0.25).toArray()
  ];
  const stepQuat = originQuat.clone();
  result["Quaternion.prototype.rotateTowards"] = [
    stepQuat.rotateTowards(endQuat, 0.2) === stepQuat,
    angles(stepQuat.toArray()),
    stepQuat.rotateTowards(endQuat, 2).toArray(),
    stepQuat.rotateTowards(endQuat, 0.1).toArray()
  ];
  const lerpSamples: number[][] = [];
  for (const t of [0, 0.5, 1]) {
    const values = [42, 0, 0, 0, 1, 0, 0.6, 0, -0.8, 7];
    THREE.Quaternion.slerpFlat(values, 3, values, 1, values, 5, t);
    lerpSamples.push(angles(values));
  }
  result["Quaternion.slerpFlat"] = lerpSamples;
  result["Quaternion.prototype.x"] = qa.x;
  result["Quaternion.prototype.y"] = qa.y;
  result["Quaternion.prototype.z"] = qa.z;
  result["Quaternion.prototype.w"] = qb.w;
  result["Quaternion.prototype.set"] = qa.clone().set(4, -2, 5, 1).toArray();
  result["Quaternion.prototype.copy"] = qa.clone().copy(qb).toArray();
  result["Quaternion.prototype.clone"] = [
    qa.clone().identity().toArray(),
    qa.toArray()
  ];
  result["Quaternion.prototype.toArray"] = qa.toArray();
  result["Quaternion.prototype.fromArray"] = qa
    .clone()
    .fromArray([3, 2, 1, -4])
    .toArray();
  result["Quaternion.prototype.dot"] = qa.dot(qb);
  result["Quaternion.prototype.length"] = qa.length();
  result["Quaternion.prototype.lengthSq"] = qa.lengthSq();
  result["Quaternion.prototype.normalize"] = qa.clone().normalize().toArray();
  result["Quaternion.prototype.identity"] = qb.clone().identity().toArray();
  result["Quaternion.prototype.invert"] = angles(qb.clone().invert().toArray());
  result["Quaternion.prototype.conjugate"] = qa.clone().conjugate().toArray();
  result["Quaternion.prototype.multiply"] = qa.clone().multiply(qb).toArray();
  result["Quaternion.prototype.premultiply"] = qa.clone().premultiply(qb).toArray();
  result["Quaternion.prototype.setFromEuler"] = angles(
    qa.clone().setFromEuler(ea).toArray()
  );
  result["Quaternion.prototype.setFromAxisAngle"] = angles(
    qa
      .clone()
      .setFromAxisAngle(new THREE.Vector3(1, 0, 0), 0.75)
      .toArray()
  );
  const sphere = new THREE.Spherical(3, 0.25, -0.75);
  const cylinder = new THREE.Cylindrical(4, 0.5, -6);
  function polar(point: any) {
    return [point.radius, Math.round(point.phi * 1e9), Math.round(point.theta * 1e9)];
  }
  function radial(point: any) {
    return [point.radius, Math.round(point.theta * 1e9), point.y];
  }
  result["Spherical.instance.radius"] = sphere.radius;
  result["Spherical.instance.phi"] = sphere.phi;
  result["Spherical.instance.theta"] = sphere.theta;
  result["Spherical.prototype.set"] = polar(new THREE.Spherical().set(5, 0.75, -0.25));
  result["Spherical.prototype.copy"] = polar(new THREE.Spherical().copy(sphere));
  result["Spherical.prototype.clone"] = [
    polar(sphere.clone().set(2, 0, 0)),
    polar(sphere)
  ];
  result["Spherical.prototype.makeSafe"] = [
    polar(sphere.clone().set(3, 0, 1).makeSafe()),
    polar(sphere.clone().set(3, 4, 1).makeSafe())
  ];
  result["Spherical.prototype.setFromVector3"] = polar(
    sphere.clone().setFromVector3(b3)
  );
  result["Spherical.prototype.setFromCartesianCoords"] = [
    polar(sphere.clone().setFromCartesianCoords(0, 0, 0)),
    polar(sphere.clone().setFromCartesianCoords(-3, 0, 4))
  ];
  result["Cylindrical.instance.radius"] = cylinder.radius;
  result["Cylindrical.instance.theta"] = cylinder.theta;
  result["Cylindrical.instance.y"] = cylinder.y;
  result["Cylindrical.prototype.set"] = radial(new THREE.Cylindrical().set(3, 0.75, 4));
  result["Cylindrical.prototype.copy"] = radial(new THREE.Cylindrical().copy(cylinder));
  result["Cylindrical.prototype.clone"] = [
    radial(cylinder.clone().set(2, 0, 0)),
    radial(cylinder)
  ];
  result["Cylindrical.prototype.setFromVector3"] = radial(
    cylinder.clone().setFromVector3(new THREE.Vector3(3, -1, -4))
  );
  result["Cylindrical.prototype.setFromCartesianCoords"] = radial(
    cylinder.clone().setFromCartesianCoords(-6, 7, 8)
  );
  const rotor = new THREE.Quaternion(0.5, 0.5, 0.5, 0.5);
  const pose = new THREE.Matrix4().makeTranslation(4, 5, 6);
  const kept = pose.elements;
  result["Matrix4.prototype.makeRotationFromQuaternion"] = [
    pose.makeRotationFromQuaternion(rotor) === pose,
    pose.elements === kept,
    pose.toArray()
  ];
  result["Matrix4.prototype.makeRotationAxis"] = [
    pose.makeRotationAxis(new THREE.Vector3(0.6, 0.8, 0), 0.75) === pose,
    pose.toArray()
  ];
  const shifted = new THREE.Vector3(3, 4, 5),
    stretched = new THREE.Vector3(2, 3, 4);
  result["Matrix4.prototype.compose"] = [
    pose.compose(shifted, rotor, stretched) === pose,
    pose.toArray(),
    pose.elements === kept
  ];
  const outPosition = new THREE.Vector3(),
    outRotation = new THREE.Quaternion(),
    outScale = new THREE.Vector3();
  function splitPose() {
    return [
      pose.decompose(outPosition, outRotation, outScale) === pose,
      outPosition.toArray(),
      outRotation.toArray(),
      outScale.toArray()
    ];
  }
  const ordinary = splitPose();
  pose.compose(shifted, rotor, new THREE.Vector3(-2, 3, 4));
  result["Matrix4.prototype.decompose"] = [ordinary, splitPose()];
  function rotateFrom(q: any) {
    pose.makeRotationFromQuaternion(q);
    return [
      outRotation.setFromRotationMatrix(pose) === outRotation,
      outRotation.toArray()
    ];
  }
  result["Quaternion.prototype.setFromRotationMatrix"] = [
    rotateFrom(new THREE.Quaternion()),
    rotateFrom(new THREE.Quaternion(1, 0, 0, 0)),
    rotateFrom(new THREE.Quaternion(0, 1, 0, 0)),
    rotateFrom(new THREE.Quaternion(0, 0, 1, 0)),
    rotateFrom(rotor)
  ];
  const axisX = new THREE.Vector3(1, 0, 0),
    axisY = new THREE.Vector3(0, 1, 0);
  result["Quaternion.prototype.setFromUnitVectors"] = [
    outRotation.setFromUnitVectors(axisX, axisY) === outRotation,
    outRotation.toArray(),
    outRotation.setFromUnitVectors(axisY, axisY).toArray(),
    outRotation
      .setFromUnitVectors(
        new THREE.Vector3(0.8, 0.6, 0),
        new THREE.Vector3(-0.8, -0.6, 0)
      )
      .toArray(),
    outRotation
      .setFromUnitVectors(
        new THREE.Vector3(0, 0.6, 0.8),
        new THREE.Vector3(0, -0.6, -0.8)
      )
      .toArray()
  ];
  const orders = ["XYZ", "YXZ", "ZXY", "ZYX", "YZX", "XZY"];
  const eulerMatrices: any[] = [],
    fromBasis: any[] = [],
    fromRotation: any[] = [],
    reordered: any[] = [];
  for (let i = 0; i < orders.length; i++) {
    const order: any = orders[i];
    const input = new THREE.Euler(0.25, -0.375, 0.5, order);
    const rotationMatrix = new THREE.Matrix4().makeTranslation(1, 2, 3);
    const keptElements = rotationMatrix.elements;
    eulerMatrices.push([
      rotationMatrix.makeRotationFromEuler(input) === rotationMatrix,
      rotationMatrix.elements === keptElements,
      rotationMatrix.toArray()
    ]);
    const restored = new THREE.Euler();
    fromBasis.push([
      restored.setFromRotationMatrix(rotationMatrix, order) === restored,
      restored.toArray()
    ]);
    const axisCycle = new THREE.Quaternion(0.5, 0.5, 0.5, 0.5);
    fromRotation.push([
      restored.setFromQuaternion(axisCycle) === restored,
      signed([restored.x, restored.y, restored.z]),
      restored.order
    ]);
    const next: any = orders[(i + 1) % orders.length];
    reordered.push([input.reorder(next) === input, input.toArray()]);
    // Force a singular middle angle in each order, with nonzero outer angles.
    const lock = new THREE.Euler(0.25, -0.375, 0.5, order);
    if (order[1] === "X") {
      lock.x = Math.PI / 2;
    } else if (order[1] === "Y") {
      lock.y = -Math.PI / 2;
    } else {
      lock.z = Math.PI / 2;
    }
    fromBasis.push(
      restored
        .setFromRotationMatrix(rotationMatrix.makeRotationFromEuler(lock))
        .toArray()
    );
  }
  result["Matrix4.prototype.makeRotationFromEuler"] = eulerMatrices;
  result["Euler.prototype.setFromRotationMatrix"] = fromBasis;
  result["Euler.prototype.setFromQuaternion"] = fromRotation;
  result["Euler.prototype.reorder"] = reordered;
  result["MathUtils.setQuaternionFromProperEuler"] = [
    "XYX",
    "YZY",
    "ZXZ",
    "XZX",
    "YXY",
    "ZYZ"
  ].map((order) => {
    const dest = new THREE.Quaternion();
    return [
      math.setQuaternionFromProperEuler(dest, 0.25, -0.75, 0.5, order) === undefined,
      dest.toArray()
    ];
  });
  return result;
}
