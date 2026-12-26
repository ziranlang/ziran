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
  // Keep the receiver and the return value observable. Clones must own
  // independent bounds, and queries must write into the supplied target.
  function marker(value: any, type: string) {
    return value["is" + type];
  }
  function bounds(type: string, value: any, point: any, move: any) {
    const field = type + ".instance.";
    const key = type + ".prototype.";
    result[field + "is" + type] = marker(value, type);
    result[field + "min"] = value.min.toArray();
    result[field + "max"] = value.max.toArray();
    const copy = value.clone();
    const original = copy.min.toArray();
    copy.min.setScalar(-11);
    result[key + "clone"] = [original, copy.min.toArray(), value.min.toArray()];
    const empty = value.clone();
    result[key + "makeEmpty"] = [empty.makeEmpty() === empty, empty.isEmpty()];
    result[key + "isEmpty"] = [value.isEmpty(), empty.isEmpty()];
    const target = point.clone();
    result[key + "getCenter"] = [
      value.getCenter(target) === target,
      target.toArray(),
      empty.getCenter(target).toArray()
    ];
    result[key + "getSize"] = [
      value.getSize(target).toArray(),
      empty.getSize(target).toArray()
    ];
    const pair = empty.setFromPoints([point, value.max, value.min]);
    result[key + "setFromPoints"] = [
      pair === empty,
      pair.min.toArray(),
      pair.max.toArray()
    ];
    const expanded = value.clone().expandByPoint(point);
    result[key + "expandByPoint"] = [expanded.min.toArray(), expanded.max.toArray()];
    const moved = value.clone().translate(move);
    result[key + "translate"] = [moved.min.toArray(), moved.max.toArray()];
    result[key + "intersectsBox"] = [
      value.intersectsBox(expanded),
      value.intersectsBox(moved)
    ];
    result[key + "containsPoint"] = [
      value.containsPoint(value.min),
      value.containsPoint(point)
    ];
    result[key + "clampPoint"] = [
      value.clampPoint(point, target) === target,
      target.toArray()
    ];
    result[key + "distanceToPoint"] = [
      value.distanceToPoint(point),
      value.distanceToPoint(value.max)
    ];
  }
  const V = (x: number, y: number, z: number) => new THREE.Vector3(x, y, z);
  bounds("Box2", rect, new THREE.Vector2(7, -7), new THREE.Vector2(10, -2));
  bounds("Box3", box, V(-5, 5, 0), V(0, 0, 7));
  const past = V(10, 6, 3);
  result["Line3.instance.start"] = line.start.toArray();
  result["Line3.instance.end"] = line.end.toArray();
  result["Line3.prototype.delta"] = line.delta(p).toArray();
  result["Line3.prototype.distanceSq"] = line.distanceSq();
  result["Line3.prototype.distance"] = line.distance();
  result["Line3.prototype.getCenter"] = line.getCenter(p).toArray();
  result["Line3.prototype.at"] = [line.at(-0.5, p).toArray(), line.at(1, p).toArray()];
  result["Line3.prototype.closestPointToPointParameter"] = [
    line.closestPointToPointParameter(past, true),
    line.closestPointToPointParameter(past, false)
  ];
  result["Line3.prototype.closestPointToPoint"] = [
    line.closestPointToPoint(past, true, p).toArray(),
    line.closestPointToPoint(past, false, p).toArray()
  ];
  result["Plane.instance.normal"] = plane.normal.toArray();
  result["Plane.instance.constant"] = plane.constant;
  result["Plane.instance.isPlane"] = marker(plane, "Plane");
  const tilted = new THREE.Plane(V(0, 3, 4), -15).normalize();
  result["Plane.prototype.normalize"] = [tilted.normal.toArray(), tilted.constant];
  result["Plane.prototype.negate"] = [
    tilted.negate() === tilted,
    tilted.normal.y,
    tilted.normal.z,
    tilted.constant
  ];
  const across = new THREE.Plane().setFromNormalAndCoplanarPoint(
    V(0, 1, 0),
    V(3, 2, 1)
  );
  result["Plane.prototype.setFromNormalAndCoplanarPoint"] = [
    across.normal.toArray(),
    across.constant
  ];
  result["Plane.prototype.coplanarPoint"] = across.coplanarPoint(p).toArray();
  result["Plane.prototype.projectPoint"] = across.projectPoint(past, p).toArray();
  result["Plane.prototype.distanceToPoint"] = [
    across.distanceToPoint(past),
    across.distanceToPoint(V(0, -1, 0))
  ];
  result["Plane.prototype.intersectLine"] = [
    across.intersectLine(line, p) === p,
    p.toArray(),
    plane.intersectLine(line, p) === p,
    p.toArray(),
    across.intersectLine(new THREE.Line3(V(1, 4, 1), V(2, 4, 1)), p) === null
  ];
  result["Plane.prototype.translate"] = across.translate(V(1, -3, 1)).constant;
  result["Sphere.instance.isSphere"] = marker(ball, "Sphere");
  result["Sphere.instance.radius"] = ball.radius;
  result["Sphere.instance.center"] = ball.center.toArray();
  result["Sphere.prototype.isEmpty"] = [new THREE.Sphere().isEmpty(), ball.isEmpty()];
  result["Sphere.prototype.intersectsSphere"] = [
    ball.intersectsSphere(new THREE.Sphere(V(4, 0, 0), 1)),
    ball.intersectsSphere(new THREE.Sphere(V(4, 0, 0), 0.5))
  ];
  const hull = new THREE.Sphere().setFromPoints([V(-2, 1, 3), V(4, 1, 3)]);
  result["Sphere.prototype.setFromPoints"] = [hull.center.toArray(), hull.radius];
  result["Sphere.prototype.containsPoint"] = [
    hull.containsPoint(V(4, 1, 3)),
    hull.containsPoint(past)
  ];
  result["Sphere.prototype.distanceToPoint"] = [
    hull.distanceToPoint(hull.center),
    hull.distanceToPoint(V(7, 1, 3))
  ];
  result["Sphere.prototype.clampPoint"] = [
    hull.clampPoint(V(-9, 1, 3), p).toArray(),
    hull.clampPoint(V(3, 1, 3), p).toArray()
  ];
  result["Sphere.prototype.translate"] = hull.translate(V(-1, -1, -3)).center.toArray();
  result["Sphere.prototype.expandByPoint"] = [
    hull.expandByPoint(V(0, 7, 0)).center.toArray(),
    hull.radius
  ];
  result["Ray.instance.origin"] = ray.origin.toArray();
  result["Ray.instance.direction"] = ray.direction.toArray();
  const directed = new THREE.Ray().set(V(1, 3, 5), V(0, 1, 0));
  result["Ray.prototype.set"] = [
    directed.origin.toArray(),
    directed.direction.toArray()
  ];
  result["Ray.prototype.lookAt"] = directed.lookAt(V(1, 3, 8)).direction.toArray();
  result["Ray.prototype.at"] = ray.at(7, p).toArray();
  result["Ray.prototype.closestPointToPoint"] = [
    ray.closestPointToPoint(V(5, 1, 9), p).toArray(),
    ray.closestPointToPoint(V(5, 1, -2), p).toArray()
  ];
  result["Ray.prototype.distanceToPoint"] = [
    ray.distanceToPoint(V(4, 4, -2)),
    ray.distanceToPoint(V(1, 0, 9))
  ];
  const forward = new THREE.Plane(z, -2);
  result["Ray.prototype.distanceToPlane"] = [
    ray.distanceToPlane(forward),
    ray.distanceToPlane(plane) === null,
    directed.distanceToPlane(forward) === null
  ];
  result["Ray.prototype.intersectPlane"] = [
    ray.intersectPlane(forward, p) === p,
    p.toArray(),
    ray.intersectPlane(plane, p) === null
  ];
  result["Ray.prototype.intersectSphere"] = [
    ray.intersectSphere(ball, p) === p,
    p.toArray(),
    directed.intersectSphere(ball, p) === null
  ];
  result["Ray.prototype.intersectBox"] = [
    ray.intersectBox(box, p) === p,
    p.toArray(),
    ray.intersectBox(other, p) === null
  ];
  result["Triangle.instance.a"] = tri.a.toArray();
  result["Triangle.instance.b"] = tri.b.toArray();
  result["Triangle.instance.c"] = tri.c.toArray();
  const flat = new THREE.Triangle(V(1, 1, 1), V(2, 2, 2), V(3, 3, 3));
  result["Triangle.prototype.getArea"] = [tri.getArea(), flat.getArea()];
  result["Triangle.prototype.getNormal"] = [
    tri.getNormal(p).toArray(),
    flat.getNormal(p).toArray()
  ];
  result["Triangle.prototype.getMidpoint"] = tri.getMidpoint(p).toArray();
  result["Triangle.prototype.getBarycoord"] = [
    tri.getBarycoord(V(2, 1, 0), p) === p,
    p.toArray(),
    flat.getBarycoord(V(0, 0, 0), p) === null
  ];
  result["Triangle.prototype.containsPoint"] = [
    tri.containsPoint(V(1, 3, 0)),
    tri.containsPoint(V(2, 3, 0)),
    flat.containsPoint(V(2, 2, 2))
  ];
  result["Frustum.instance.planes"] = frustum.planes.map((face: any) => face.constant);
  result["Frustum.prototype.setFromProjectionMatrix"] = [
    frustum.setFromProjectionMatrix(new THREE.Matrix4().makeScale(4, 2, 1)) === frustum,
    frustum.planes.map((face: any) => face.constant)
  ];
  result["Frustum.prototype.containsPoint"] = [
    frustum.containsPoint(V(0.25, 0, 0)),
    frustum.containsPoint(V(0.5, 0, 0))
  ];
  const remote = new THREE.Sphere(V(5, 0, 0), 0.5);
  result["Frustum.prototype.intersectsSphere"] = [
    frustum.intersectsSphere(ball),
    frustum.intersectsSphere(remote)
  ];
  result["Frustum.prototype.intersectsBox"] = [
    frustum.intersectsBox(box),
    frustum.intersectsBox(other)
  ];
  result["FrustumArray.prototype.containsPoint"] = [
    union.containsPoint(V(0, 0, 0), views),
    union.containsPoint(V(5, 0, 0), views),
    union.containsPoint(V(2, 0, 0), views)
  ];
  result["FrustumArray.prototype.intersectsBox"] = [
    union.intersectsBox(other, views),
    union.intersectsBox(box.clone().translate(V(10, 0, 0)), views)
  ];
  const cast = new THREE.Raycaster(V(0, 2, 5), V(0, 0, -1), 1, 20);
  result["Raycaster.instance.near"] = cast.near;
  result["Raycaster.instance.far"] = cast.far;
  result["Raycaster.instance.layers"] = cast.layers.mask;
  result["Raycaster.instance.ray"] = cast.ray.at(2, p).toArray();
  result["Raycaster.prototype.set"] = [
    cast.set(V(3, 2, 1), V(1, 0, 0)) === undefined,
    cast.ray.origin.toArray(),
    cast.ray.direction.toArray()
  ];
  const camera = new THREE.PerspectiveCamera(60, 1, 1, 20);
  cast.setFromCamera(new THREE.Vector2(0, 0), camera);
  result["Raycaster.instance.camera"] = cast.camera === camera;
  result["Raycaster.prototype.setFromCamera"] = [
    cast.ray.origin.toArray(),
    cast.ray.direction.toArray()
  ];
  const coeff = [99];
  for (let i = 0; i < 27; i++) {
    coeff.push(i + 1);
  }
  result["SphericalHarmonics3.prototype.fromArray"] = [
    sh.fromArray(coeff, 1) === sh,
    sh.coefficients[8].toArray()
  ];
  result["SphericalHarmonics3.instance.coefficients"] = sh.coefficients.map((v: any) =>
    v.toArray()
  );
  result["SphericalHarmonics3.instance.isSphericalHarmonics3"] = marker(
    sh,
    "SphericalHarmonics3"
  );
  result["SphericalHarmonics3.prototype.toArray"] = sh.toArray([42], 1);
  result["SphericalHarmonics3.prototype.scale"] = sh.scale(0.5).toArray();
  result["SphericalHarmonics3.prototype.getAt"] = sh
    .getAt(z, p)
    .toArray()
    .map((v: number) => Math.round(v * 1e8));
  result["SphericalHarmonics3.prototype.getIrradianceAt"] = sh
    .getIrradianceAt(z, p)
    .toArray()
    .map((v: number) => Math.round(v * 1e8));
  result["SphericalHarmonics3.prototype.zero"] = sh.zero().toArray();
  return result;
}
