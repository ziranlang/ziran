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
  const a4 = new THREE.Vector4(-1, 1, -1, 1),
    b4 = new THREE.Vector4(5, 2, -2, 3);
  vectorMembers("Vector4", a4, b4);
  result["Vector4.prototype.isVector4"] = a4.isVector4;
  result["Vector4.instance.z"] = [a4.z, b4.z];
  result["Vector4.instance.w"] = [a4.w, b4.w];
  result["Vector4.prototype.set"] = a4.clone().set(-3, 8, 12, 2).toArray();
  result["Vector4.prototype.applyMatrix4"] = b4.clone().applyMatrix4(m4).toArray();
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
    result[key + "multiplyMatrices"] = twin.multiplyMatrices(a, b).toArray();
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
  const ea = new THREE.Euler(1, -2, 3, "ZYX");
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
  return result;
}
