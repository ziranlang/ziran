import { THREE } from "./reference.ts";

export function spatial() {
  const result: any = {};
  const p = new THREE.Vector3();
  const uv = new THREE.Vector2();
  const rect = new THREE.Box2().setFromPoints([
    new THREE.Vector2(-2, 5),
    new THREE.Vector2(4, 1)
  ]);
  rect.expandByPoint(new THREE.Vector2(3, -3));
  result.Box2 = [
    rect.getCenter(uv).toArray(),
    rect.getSize(uv).toArray(),
    rect.distanceToPoint(new THREE.Vector2(7, 9))
  ];
  const box = new THREE.Box3().setFromPoints([
    new THREE.Vector3(-2, -1, -2),
    new THREE.Vector3(2, 1, 2)
  ]);
  const other = box.clone().translate(new THREE.Vector3(5, 0, 0));
  result.Box3 = [
    box.intersectsBox(other),
    other.getCenter(p).toArray(),
    box.getSize(p).toArray(),
    box.containsPoint(new THREE.Vector3(2, 1, 0))
  ];
  const line = new THREE.Line3(new THREE.Vector3(1, 2, 3), new THREE.Vector3(7, 2, 3));
  result.Line3 = [
    line.closestPointToPoint(new THREE.Vector3(10, 5, 1), true, p).toArray(),
    line.at(0.25, p).toArray(),
    line.distanceSq()
  ];
  const plane = new THREE.Plane(new THREE.Vector3(2, 0, 0), -6).normalize();
  const hit = plane.intersectLine(line, p);
  result.Plane = [
    hit === null,
    p.toArray(),
    plane.distanceToPoint(line.end),
    plane.projectPoint(new THREE.Vector3(5, -1, 2), p).toArray()
  ];
  const ball = new THREE.Sphere(new THREE.Vector3(), 1);
  ball.expandByPoint(new THREE.Vector3(3, 0, 0));
  result.Sphere = [
    ball.center.toArray(),
    ball.radius,
    ball.containsPoint(new THREE.Vector3(-2, 0, 0)),
    ball.distanceToPoint(new THREE.Vector3(1, 5, 0))
  ];
  const ray = new THREE.Ray(new THREE.Vector3(1, 0, 6), new THREE.Vector3(0, 0, -1));
  const s = ray.intersectSphere(ball, p);
  const entry = p.toArray();
  const b = ray.intersectBox(box, p);
  result.Ray = [
    s === null,
    entry,
    b === null,
    p.toArray(),
    ray.intersectBox(other, p) === null,
    ray.distanceToPoint(new THREE.Vector3(4, 4, 6))
  ];
  const tri = new THREE.Triangle(
    new THREE.Vector3(),
    new THREE.Vector3(4, 0, 0),
    new THREE.Vector3(0, 4, 0)
  );
  tri.getBarycoord(new THREE.Vector3(1, 2, 0), p);
  result.Triangle = [
    tri.getArea(),
    p.toArray(),
    tri.getNormal(p).toArray(),
    tri.containsPoint(new THREE.Vector3(4, 4, 0))
  ];
  const frustum = new THREE.Frustum().setFromProjectionMatrix(
    new THREE.Matrix4().makeScale(2, 1, 1)
  );
  result.Frustum = [
    frustum.containsPoint(new THREE.Vector3(0.75, 0, 0)),
    frustum.intersectsBox(box),
    frustum.intersectsBox(other),
    frustum.intersectsSphere(ball)
  ];
  const views = {
    cameras: [
      {
        projectionMatrix: new THREE.Matrix4(),
        matrixWorldInverse: new THREE.Matrix4()
      },
      {
        projectionMatrix: new THREE.Matrix4(),
        matrixWorldInverse: new THREE.Matrix4().makeTranslation(-5, 0, 0)
      }
    ]
  };
  const union = new THREE.FrustumArray();
  result.FrustumArray = [
    union.containsPoint(new THREE.Vector3(5, 0, 0), views),
    union.containsPoint(new THREE.Vector3(2, 0, 0), views),
    union.intersectsBox(other, views)
  ];
  const caster = new THREE.Raycaster();
  const origin = new THREE.Vector3(2, 3, 4);
  caster.set(origin, new THREE.Vector3(0, -1, 0));
  origin.setScalar(0);
  result.Raycaster = [
    caster.ray.origin.toArray(),
    caster.ray.at(3, p).toArray(),
    caster.ray.direction.toArray()
  ];
  const sh = new THREE.SphericalHarmonics3();
  sh.coefficients[0].set(1, 2, 3);
  sh.coefficients[2].set(3, 2, 1);
  sh.scale(0.5);
  const z = new THREE.Vector3(0, 0, 1);
  result.SphericalHarmonics3 = [
    Math.round(sh.getAt(z, p).x * 100000),
    Math.round(sh.getIrradianceAt(z, p).z * 100000),
    sh.toArray()[6],
    sh.zero().toArray()[6]
  ];
  return result;
}
