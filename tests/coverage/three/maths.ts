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
  return result;
}
