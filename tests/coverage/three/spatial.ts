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
    function interval(b: any) {
      return [b.min.toArray(), b.max.toArray()];
    }
    const lo = point.clone().setScalar(-4),
      hi = point.clone().setScalar(6);
    const region = value.clone();
    result[key + "set"] = [
      region.set(lo, hi) === region,
      region.min !== lo,
      region.max !== hi,
      interval(region)
    ];
    const saved = region.clone().makeEmpty();
    result[key + "copy"] = [
      saved.copy(region) === saved,
      saved.min !== region.min,
      interval(saved)
    ];
    saved.max.x = 4;
    result[key + "equals"] = [region.equals(saved), region.equals(region.clone())];
    result[key + "containsBox"] = [
      region.containsBox(saved),
      saved.containsBox(region),
      region.containsBox(region)
    ];
    const portion = region.getParameter(point, target);
    result[key + "getParameter"] = [portion === target, portion.toArray()];
    const sized = region.clone().setFromCenterAndSize(point, hi);
    result[key + "setFromCenterAndSize"] = interval(sized);
    result[key + "expandByVector"] = interval(sized.clone().expandByVector(move));
    result[key + "expandByScalar"] = [
      interval(region.clone().expandByScalar(2)),
      interval(region.clone().expandByScalar(-1))
    ];
    const disjoint = region.clone().translate(hi.clone().setScalar(20));
    const overlap = region.clone().translate(hi);
    const emptyOverlap = disjoint.clone().intersect(region);
    result[key + "intersect"] = [
      interval(region.clone().intersect(overlap)),
      emptyOverlap.isEmpty(),
      interval(emptyOverlap.expandByPoint(point))
    ];
    result[key + "union"] = [
      interval(region.clone().union(disjoint)),
      interval(region.clone().union(region.clone().makeEmpty()))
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
  const segment = new THREE.Line3(),
    initialStart = segment.start;
  const sourceStart = V(1, 2, 3);
  result["Line3.prototype.set"] = [
    segment.set(sourceStart, V(7, 2, 3)) === segment,
    segment.start === initialStart,
    segment.start !== sourceStart,
    segment.end.toArray()
  ];
  const twin = segment.clone();
  result["Line3.prototype.clone"] = [
    twin !== segment,
    twin.end !== segment.end,
    twin.start.toArray()
  ];
  result["Line3.prototype.applyMatrix4"] = [
    twin.applyMatrix4(new THREE.Matrix4().makeTranslation(2, -1, 5)) === twin,
    twin.start.toArray(),
    twin.end.toArray(),
    segment.end.toArray()
  ];
  result["Line3.prototype.equals"] = [segment.equals(line), twin.equals(line)];
  result["Line3.prototype.copy"] = [
    segment.copy(twin) === segment,
    segment.start === initialStart,
    segment.start.toArray(),
    segment.end.toArray()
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
  const boxMember = "Box3.prototype.",
    sphereMember = "Sphere.prototype.";
  const points3 = [-2, 7, 6, 8, -4, 12, 3, 6, -5];
  const extent = new THREE.Box3();
  result[boxMember + "setFromArray"] = [
    extent.setFromArray([]).isEmpty(),
    1 / extent.setFromArray([0, -0, 0, -0, 0, 2]).min.x < 0,
    1 / extent.max.y > 0,
    Number.isNaN(extent.setFromArray([1, NaN, 2, 3, 4, 5]).max.y),
    extent.setFromArray([1, 2, 3, 4]).max.x,
    Number.isNaN(extent.min.y),
    Number.isNaN(extent.max.z),
    extent.setFromArray(points3) === extent,
    extent.min.toArray(),
    extent.max.toArray()
  ];
  const position3 = new THREE.Float32BufferAttribute(points3, 3);
  position3.setX(0, -7);
  result[boxMember + "setFromBufferAttribute"] = [
    extent
      .setFromBufferAttribute(
        new THREE.Int8BufferAttribute([-128, 0, 127, 127, -127, 0], 3, true)
      )
      .min.toArray(),
    extent
      .setFromBufferAttribute(
        new THREE.Float32BufferAttribute([1, 2, 3, 999, 4, 5, 6, 999], 4)
      )
      .max.toArray(),
    extent
      .setFromBufferAttribute(
        new THREE.InterleavedBufferAttribute(
          new THREE.InterleavedBuffer(
            new THREE.Float32BufferAttribute([999, -1, 2, 3, 999, 4, -5, 6], 1).array,
            4
          ),
          3,
          1
        ) as any
      )
      .min.toArray(),
    extent.setFromBufferAttribute(position3) === extent,
    extent.min.toArray(),
    extent.max.toArray()
  ];
  const serializedBox = extent.toJSON();
  result[boxMember + "toJSON"] = serializedBox;
  extent.makeEmpty();
  result[boxMember + "fromJSON"] = [
    extent.fromJSON(serializedBox) === extent,
    extent.min.toArray(),
    extent.max.toArray()
  ];
  const transform3 = new THREE.Matrix4().set(
    0,
    -2,
    0,
    1,
    3,
    0,
    0,
    -1,
    0,
    0,
    -1,
    7,
    0,
    0,
    0,
    1
  );
  result[boxMember + "applyMatrix4"] = [
    extent.applyMatrix4(transform3) === extent,
    extent.min.toArray(),
    extent.max.toArray(),
    new THREE.Box3().applyMatrix4(transform3).isEmpty()
  ];
  const enclosing = new THREE.Sphere();
  result[boxMember + "getBoundingSphere"] = [
    box.getBoundingSphere(enclosing) === enclosing,
    enclosing.center.toArray(),
    enclosing.radius,
    new THREE.Box3().getBoundingSphere(enclosing).isEmpty()
  ];
  const tangent = new THREE.Sphere(V(4, 0, 0), 2);
  const farAway = new THREE.Sphere(V(4, 0, 1), 1);
  const touching = new THREE.Plane(V(-1, 0, 0), 2);
  const apart = new THREE.Plane(V(1, 0, 0), -7);
  result[boxMember + "intersectsSphere"] = [
    box.intersectsSphere(tangent),
    box.intersectsSphere(farAway)
  ];
  result[boxMember + "intersectsPlane"] = [
    box.intersectsPlane(touching),
    box.intersectsPlane(apart)
  ];
  result[sphereMember + "intersectsBox"] = [
    tangent.intersectsBox(box),
    farAway.intersectsBox(box)
  ];
  result[sphereMember + "intersectsPlane"] = [
    tangent.intersectsPlane(touching),
    tangent.intersectsPlane(apart)
  ];
  const unitBall = new THREE.Sphere();
  const origin3 = V(1, 2, 3);
  result[sphereMember + "set"] = [
    unitBall.set(origin3, 2) === unitBall,
    unitBall.center !== origin3,
    unitBall.center.toArray(),
    unitBall.radius
  ];
  const clonedBall = unitBall.clone();
  result[sphereMember + "clone"] = [
    clonedBall !== unitBall,
    clonedBall.center !== unitBall.center,
    clonedBall.center.toArray(),
    clonedBall.radius
  ];
  result[sphereMember + "makeEmpty"] = [
    clonedBall.makeEmpty() === clonedBall,
    clonedBall.center.toArray(),
    clonedBall.radius,
    clonedBall.isEmpty()
  ];
  result[sphereMember + "equals"] = [
    unitBall.equals(clonedBall),
    unitBall.equals(unitBall.clone()),
    unitBall.equals(new THREE.Sphere(origin3, 1))
  ];
  result[sphereMember + "copy"] = [
    clonedBall.copy(unitBall) === clonedBall,
    clonedBall.center !== unitBall.center,
    clonedBall.center.toArray(),
    clonedBall.radius
  ];
  const encodedBall = unitBall.toJSON();
  result[sphereMember + "toJSON"] = encodedBall;
  result[sphereMember + "fromJSON"] = [
    clonedBall.makeEmpty().fromJSON(encodedBall) === clonedBall,
    clonedBall.center.toArray(),
    clonedBall.radius
  ];
  result[sphereMember + "applyMatrix4"] = [
    unitBall.applyMatrix4(transform3) === unitBall,
    unitBall.center.toArray(),
    unitBall.radius
  ];
  const surrounding = new THREE.Box3();
  result[sphereMember + "getBoundingBox"] = [
    unitBall.getBoundingBox(surrounding) === surrounding,
    surrounding.min.toArray(),
    surrounding.max.toArray(),
    new THREE.Sphere().getBoundingBox(surrounding).isEmpty()
  ];
  const unionBall = new THREE.Sphere();
  result[sphereMember + "union"] = [
    unionBall.union(tangent) === unionBall,
    unionBall.toJSON(),
    unionBall.union(new THREE.Sphere()).toJSON(),
    unionBall.union(new THREE.Sphere(V(4, 0, 0), 3)).toJSON(),
    unionBall.union(new THREE.Sphere(V(-4, 0, 0), 1)).toJSON()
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
  const face = new THREE.Plane();
  const savedNormal = face.normal;
  const sourceNormal = V(3, -2, 1);
  result["Plane.prototype.set"] = [
    face.set(sourceNormal, -5) === face,
    face.normal === savedNormal,
    face.normal === sourceNormal,
    face.normal.toArray(),
    face.constant
  ];
  result["Plane.prototype.setComponents"] = [
    face.setComponents(-2, 3, 5, 7).normal.toArray(),
    face.constant
  ];
  const cornerA = V(0, 0, 3),
    cornerB = V(2, 0, 3),
    cornerC = V(0, 4, 3);
  result["Plane.prototype.setFromCoplanarPoints"] = [
    face.setFromCoplanarPoints(cornerA, cornerC, cornerB).normal.toArray(),
    face.constant,
    face.setFromCoplanarPoints(cornerA, cornerB, cornerC).normal.toArray(),
    face.constant
  ];
  result["Plane.prototype.equals"] = [
    face.equals(face.clone()),
    face.equals(face.clone().translate(z)),
    face.equals(face.clone().negate())
  ];
  const contactBall = new THREE.Sphere(V(0, 0, 1), 2);
  result["Plane.prototype.distanceToSphere"] = [
    face.distanceToSphere(contactBall),
    face.distanceToSphere(new THREE.Sphere(V(2, 3, 7), 1))
  ];
  result["Plane.prototype.intersectsLine"] = [
    face.intersectsLine(new THREE.Line3(V(0, 0, 5), V(0, 0, 1))),
    face.intersectsLine(new THREE.Line3(cornerA, cornerB)),
    face.intersectsLine(new THREE.Line3(cornerB, p.setScalar(0)))
  ];
  result["Plane.prototype.intersectsBox"] = [
    face.intersectsBox(box),
    face.intersectsBox(box.clone().translate(z))
  ];
  result["Plane.prototype.intersectsSphere"] = [
    face.intersectsSphere(contactBall),
    face.intersectsSphere(new THREE.Sphere(V(0, 0, 1), 1))
  ];
  const movedFace = new THREE.Matrix4().makeScale(1, 2, 4).setPosition(0, 2, 1);
  const autoPlane = face.clone().applyMatrix4(movedFace);
  const withInverse = face
    .clone()
    .applyMatrix4(movedFace, new THREE.Matrix3().getNormalMatrix(movedFace));
  result["Plane.prototype.applyMatrix4"] = [
    autoPlane.normal.toArray(),
    autoPlane.constant,
    withInverse.normal.toArray(),
    withInverse.constant,
    autoPlane.distanceToPoint(V(0, 0, 13))
  ];
  const redirected = ray.clone();
  redirected.origin.x = -7;
  result["Ray.prototype.clone"] = [
    redirected.origin.toArray(),
    ray.origin.toArray(),
    redirected.direction === ray.direction
  ];
  const oldOrigin = redirected.origin;
  result["Ray.prototype.copy"] = [
    redirected.copy(ray) === redirected,
    oldOrigin === redirected.origin,
    redirected.origin.toArray(),
    redirected.direction.toArray()
  ];
  result["Ray.prototype.equals"] = [
    redirected.equals(ray),
    redirected.equals(directed)
  ];
  result["Ray.prototype.recast"] = [
    redirected.recast(3).origin.toArray(),
    redirected.recast(-2).origin.toArray(),
    redirected.direction.toArray()
  ];
  const shiftedRay = redirected.applyMatrix4(movedFace);
  result["Ray.prototype.applyMatrix4"] = [
    shiftedRay === redirected,
    shiftedRay.origin.toArray(),
    shiftedRay.direction.toArray()
  ];
  result["Ray.prototype.distanceSqToPoint"] = [
    ray.distanceSqToPoint(V(4, 4, 0)),
    ray.distanceSqToPoint(V(4, 4, 9))
  ];
  result["Ray.prototype.intersectsBox"] = [
    ray.intersectsBox(box),
    ray.intersectsBox(other)
  ];
  result["Ray.prototype.intersectsPlane"] = [
    ray.intersectsPlane(face),
    ray.intersectsPlane(plane),
    ray.intersectsPlane(new THREE.Plane(V(1, 0, 0), -1)),
    ray.intersectsPlane(new THREE.Plane(z, -10))
  ];
  result["Ray.prototype.intersectsSphere"] = [
    ray.intersectsSphere(new THREE.Sphere(V(2, 0, 0), 1)),
    ray.intersectsSphere(new THREE.Sphere(V(1, 0, 2), -1)),
    ray.intersectsSphere(new THREE.Sphere(V(1, 0, 10), 1))
  ];
  const facet = new THREE.Triangle();
  const storedA = facet.a;
  result["Triangle.prototype.set"] = [
    facet.set(cornerA, cornerB, cornerC) === facet,
    facet.a === storedA,
    facet.a !== cornerA,
    facet.b.toArray(),
    facet.c.toArray()
  ];
  const copiedFace = facet.clone();
  copiedFace.c.y = -8;
  result["Triangle.prototype.clone"] = [
    copiedFace.c.toArray(),
    facet.c.toArray(),
    copiedFace.a === facet.a
  ];
  result["Triangle.prototype.copy"] = [
    copiedFace.copy(facet) === copiedFace,
    copiedFace.c.toArray(),
    copiedFace.c === facet.c
  ];
  result["Triangle.prototype.equals"] = [
    copiedFace.equals(facet),
    copiedFace.equals(tri)
  ];
  const facePlane = new THREE.Plane();
  result["Triangle.prototype.getPlane"] = [
    facet.getPlane(facePlane) === facePlane,
    facePlane.normal.toArray(),
    facePlane.constant
  ];
  const down = V(0, 0, -1);
  result["Triangle.prototype.isFrontFacing"] = [
    facet.isFrontFacing(down),
    facet.isFrontFacing(z),
    flat.isFrontFacing(down)
  ];
  result["Triangle.isFrontFacing"] = [
    THREE.Triangle.isFrontFacing(cornerA, cornerC, cornerB, down),
    THREE.Triangle.isFrontFacing(cornerA, cornerC, cornerB, z)
  ];
  result["Triangle.getNormal"] = [
    THREE.Triangle.getNormal(cornerA, cornerC, cornerB, p) === p,
    p.toArray(),
    THREE.Triangle.getNormal(flat.a, flat.b, flat.c, p).toArray()
  ];
  const inside = V(0.5, 2, 7);
  result["Triangle.containsPoint"] = [
    THREE.Triangle.containsPoint(inside, cornerA, cornerB, cornerC),
    THREE.Triangle.containsPoint(V(3, 1, 3), cornerA, cornerB, cornerC),
    THREE.Triangle.containsPoint(inside, flat.a, flat.b, flat.c)
  ];
  result["Triangle.getBarycoord"] = [
    THREE.Triangle.getBarycoord(inside, cornerA, cornerB, cornerC, p) === p,
    p.toArray(),
    THREE.Triangle.getBarycoord(inside, flat.a, flat.b, flat.c, p) === null,
    p.toArray()
  ];
  const coordA = new THREE.Vector2(1, 2),
    coordB = new THREE.Vector2(4, -2),
    coordC = new THREE.Vector2(0, 8);
  result["Triangle.prototype.getInterpolation"] = [
    facet.getInterpolation(inside, coordA, coordB, coordC, uv) === uv,
    uv.toArray(),
    flat.getInterpolation(inside, coordA, coordB, coordC, uv) === null,
    uv.toArray()
  ];
  result["Triangle.getInterpolation"] = [
    THREE.Triangle.getInterpolation(
      inside,
      cornerA,
      cornerB,
      cornerC,
      tri.a,
      tri.b,
      tri.c,
      p
    ) === p,
    p.toArray(),
    THREE.Triangle.getInterpolation(
      inside,
      flat.a,
      flat.b,
      flat.c,
      tri.a,
      tri.b,
      tri.c,
      p
    ) === null,
    p.toArray()
  ];
  const attr = new THREE.Float32BufferAttribute(
    [2, 4, 6, 8, 4, 0, 1, 3, 1, 1, 2, 2],
    4
  );
  const vec4 = new THREE.Vector4();
  result["Triangle.getInterpolatedAttribute"] = [
    THREE.Triangle.getInterpolatedAttribute(attr, 2, 0, 1, V(0.5, 0.25, 0.25), vec4) ===
      vec4,
    vec4.toArray(),
    THREE.Triangle.getInterpolatedAttribute(attr, 1, 2, 0, V(0, 1, 0), uv).toArray()
  ];
  result["Triangle.prototype.setFromPointsAndIndices"] = [
    facet.setFromPointsAndIndices([cornerC, cornerB, cornerA], 1, 0, 2) === facet,
    facet.a.toArray(),
    facet.b.toArray(),
    facet.c.toArray()
  ];
  result["Triangle.prototype.setFromAttributeAndIndices"] = [
    facet.setFromAttributeAndIndices(attr, 2, 1, 0) === facet,
    facet.a.toArray(),
    facet.b.toArray(),
    facet.c.toArray()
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
  const volume = new THREE.Frustum(),
    faces = frustum.planes,
    left = volume.planes[0];
  result["Frustum.prototype.set"] = [
    volume.set(faces[0], faces[1], faces[2], faces[3], faces[4], faces[5]) === volume,
    volume.planes[0] === left,
    left !== faces[0],
    volume.containsPoint(V(0.5, 0, 0))
  ];
  const duplicate = volume.clone();
  duplicate.planes[0].constant = 10;
  result["Frustum.prototype.clone"] = [
    duplicate.planes[0].normal !== left.normal,
    left.constant,
    duplicate.containsPoint(V(1, 0, 0)),
    volume.containsPoint(V(1, 0, 0))
  ];
  result["Frustum.prototype.copy"] = [
    volume.copy(duplicate) === volume,
    volume.planes[0] === left,
    left.constant,
    volume.containsPoint(V(1, 0, 0))
  ];
  const boundsGeometry = new THREE.BufferGeometry().setFromPoints([
    V(-0.25, 0, 0),
    V(0.25, 0, 0)
  ]);
  const targetMesh = new THREE.Mesh(boundsGeometry, new THREE.MeshBasicMaterial());
  const beforeMove = frustum.intersectsObject(targetMesh);
  targetMesh.position.x = 5;
  targetMesh.updateMatrixWorld();
  result["Frustum.prototype.intersectsObject"] = [
    beforeMove,
    frustum.intersectsObject(targetMesh),
    boundsGeometry.boundingSphere!.center.toArray(),
    boundsGeometry.boundingSphere!.radius
  ];
  const billboard = new THREE.Sprite();
  billboard.position.x = 1.2;
  billboard.updateMatrixWorld();
  const centered = frustum.intersectsSprite(billboard);
  billboard.center.set(0, 0);
  result["Frustum.prototype.intersectsSprite"] = [
    centered,
    frustum.intersectsSprite(billboard)
  ];
  result["FrustumArray.instance.coordinateSystem"] = union.coordinateSystem;
  union.coordinateSystem = THREE.WebGPUCoordinateSystem;
  const fresh = union.clone();
  result["FrustumArray.prototype.clone"] = [
    fresh !== union,
    fresh.coordinateSystem,
    union.coordinateSystem
  ];
  const firstEye = new THREE.PerspectiveCamera(),
    secondEye = new THREE.PerspectiveCamera();
  firstEye.projectionMatrix.identity();
  secondEye.projectionMatrix.identity();
  secondEye.matrixWorldInverse.makeTranslation(-5, 0, 0);
  const eyes = new THREE.ArrayCamera([firstEye, secondEye]);
  const oneEye = new THREE.ArrayCamera([firstEye]);
  result["FrustumArray.prototype.intersectsObject"] = [
    union.intersectsObject(targetMesh, oneEye),
    union.intersectsObject(targetMesh, eyes),
    union.intersectsObject(targetMesh, new THREE.ArrayCamera())
  ];
  billboard.position.x = 5;
  billboard.updateMatrixWorld();
  result["FrustumArray.prototype.intersectsSprite"] = [
    union.intersectsSprite(billboard, eyes),
    union.intersectsSprite(billboard, oneEye)
  ];
  result["FrustumArray.prototype.intersectsSphere"] = [
    union.intersectsSphere(remote, views),
    union.intersectsSphere(remote, { cameras: [] }),
    union.intersectsSphere(new THREE.Sphere(V(2.5, 0, 0), 0.25), views)
  ];
  const cast = new THREE.Raycaster(V(0, 2, 5), V(0, 0, -1), 1, 20);
  const queries = new THREE.Raycaster();
  queries.params.Points.threshold = 0.125;
  result["Raycaster.instance.params"] = [queries.params, cast.params.Points.threshold];
  const control: any = new THREE.WebXRController().getTargetRaySpace();
  control.position.set(2, 3, 4);
  control.scale.set(2, 3, 4);
  control.updateMatrix();
  control.updateMatrixWorld();
  result["Raycaster.prototype.setFromXRController"] = [
    queries.setFromXRController(control) === queries,
    queries.ray.origin.toArray(),
    queries.ray.direction.toArray().map((v) => v + 0)
  ];
  const branch = new THREE.Group(),
    farNode: any = new THREE.Object3D(),
    nearNode: any = new THREE.Object3D();
  farNode.raycast = (query: any, hits: any[]) => {
    hits.push({ distance: 8, object: farNode });
  };
  nearNode.raycast = (query: any, hits: any[]) => {
    hits.push({ distance: 2, object: nearNode });
  };
  branch.add(farNode, nearNode);
  branch.layers.set(3);
  const found: any[] = [{ distance: 5 }];
  result["Raycaster.prototype.intersectObject"] = [
    queries.intersectObject(branch, false).length,
    queries.intersectObject(branch, true, found) === found,
    found.map((h) => h.distance)
  ];
  nearNode.layers.set(4);
  const single = queries.intersectObjects([nearNode, farNode]);
  queries.layers.enable(4);
  result["Raycaster.prototype.intersectObjects"] = [
    single.map((h) => h.distance),
    queries.intersectObjects([farNode, nearNode]).map((h) => h.distance)
  ];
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
  const basis: number[] = [0, 0, 0, 0, 0, 0, 0, 0, 0, 37];
  THREE.SphericalHarmonics3.getBasisAt(V(2 / 3, -2 / 3, 1 / 3), basis);
  result["SphericalHarmonics3.getBasisAt"] = basis;
  const lighting = new THREE.SphericalHarmonics3(),
    saved = lighting.coefficients[0];
  result["SphericalHarmonics3.prototype.set"] = [
    lighting.set(sh.coefficients) === lighting,
    lighting.coefficients[0] === saved,
    saved !== sh.coefficients[0],
    lighting.toArray()
  ];
  const lightCopy = lighting.clone();
  lightCopy.coefficients[8].x = -8;
  result["SphericalHarmonics3.prototype.clone"] = [
    lightCopy !== lighting,
    lightCopy.coefficients[8] !== lighting.coefficients[8],
    lighting.coefficients[8].x,
    lightCopy.coefficients[8].x
  ];
  result["SphericalHarmonics3.prototype.equals"] = [
    lighting.equals(sh),
    lighting.equals(lightCopy)
  ];
  result["SphericalHarmonics3.prototype.add"] = [
    lighting.add(lightCopy) === lighting,
    lighting.toArray()
  ];
  result["SphericalHarmonics3.prototype.addScaledSH"] = [
    lighting.addScaledSH(sh, -0.5) === lighting,
    lighting.toArray()
  ];
  result["SphericalHarmonics3.prototype.lerp"] = [
    lighting.lerp(lightCopy, 0.25) === lighting,
    lighting.toArray()
  ];
  result["SphericalHarmonics3.prototype.copy"] = [
    lighting.copy(lightCopy) === lighting,
    lighting.coefficients[0] === saved,
    lighting.toArray()
  ];
  lightCopy.coefficients[1].set(Infinity, NaN, -Infinity);
  result["SphericalHarmonics3.prototype.zero"] = [
    sh.zero().toArray(),
    lightCopy.zero().coefficients[1].toArray()
  ];
  const triProbe = new THREE.Triangle(
    new THREE.Vector3(),
    new THREE.Vector3(4, 0, 0),
    new THREE.Vector3(0, 4, 0)
  );
  const probes = [
    new THREE.Vector3(-1, -1, 2),
    new THREE.Vector3(6, -1, 1),
    new THREE.Vector3(-1, 5, 0),
    new THREE.Vector3(2, -1, 0),
    new THREE.Vector3(-1, 2, 0),
    new THREE.Vector3(3, 3, 2),
    new THREE.Vector3(1, 1, 5)
  ];
  result["Triangle.prototype.closestPointToPoint"] = probes.map((point) => [
    triProbe.closestPointToPoint(point, p) === p,
    p.toArray()
  ]);
  const regions = [
    new THREE.Box3(),
    new THREE.Box3(new THREE.Vector3(1, 1, -1), new THREE.Vector3(2, 2, 1)),
    new THREE.Box3(new THREE.Vector3(3, 3, -1), new THREE.Vector3(4, 4, 1)),
    new THREE.Box3(new THREE.Vector3(2, 2, 0), new THREE.Vector3(3, 3, 1)),
    new THREE.Box3(new THREE.Vector3(0, 0, 1), new THREE.Vector3(4, 4, 2))
  ];
  result["Box3.prototype.intersectsTriangle"] = regions.map((box) =>
    box.intersectsTriangle(triProbe)
  );
  result["Triangle.prototype.intersectsBox"] = regions.map((box) =>
    triProbe.intersectsBox(box)
  );
  function castFace(x: number, z: number, dz: number, cull: boolean) {
    const beam = new THREE.Ray(
      new THREE.Vector3(x, 1, z),
      new THREE.Vector3(dz === 0 ? 1 : 0, 0, dz)
    );
    p.set(9, 8, 7);
    const contact = beam.intersectTriangle(triProbe.a, triProbe.b, triProbe.c, cull, p);
    return [contact === p, contact === null, p.toArray()];
  }
  result["Ray.prototype.intersectTriangle"] = [
    castFace(1, 3, -1, true),
    castFace(3, -3, 1, false),
    castFace(1, -3, 1, true),
    castFace(4, 1, -1, false),
    castFace(1, -1, -1, false),
    castFace(1, 2, 0, false)
  ];
  const baseLine = new THREE.Line3(triProbe.a, triProbe.b);
  const crossing = new THREE.Line3(
    new THREE.Vector3(2, -2, 3),
    new THREE.Vector3(2, 2, 3)
  );
  const parallel = new THREE.Line3(
    new THREE.Vector3(5, 1, 0),
    new THREE.Vector3(7, 1, 0)
  );
  const dotLine = new THREE.Line3(triProbe.c, triProbe.c);
  const otherPoint = new THREE.Vector3();
  function lineGap(first: any, second: any) {
    return [
      first.distanceSqToLine3(second, p, otherPoint),
      p.toArray(),
      otherPoint.toArray(),
      first.distanceSqToLine3(second)
    ];
  }
  result["Line3.prototype.distanceSqToLine3"] = [
    lineGap(baseLine, crossing),
    lineGap(baseLine, parallel),
    lineGap(dotLine, baseLine),
    lineGap(crossing, dotLine),
    lineGap(dotLine, new THREE.Line3())
  ];
  const queryRay = new THREE.Ray(
    new THREE.Vector3(1, 1, 0),
    new THREE.Vector3(1, 0, 0)
  );
  const onRay = new THREE.Vector3(),
    onSegment = new THREE.Vector3();
  function segmentGap(x: number, y: number, dx: number, dy: number) {
    const start = new THREE.Vector3(x, y, 2),
      end = new THREE.Vector3(x + dx, y + dy, 2);
    return [
      queryRay.distanceSqToSegment(start, end, onRay, onSegment),
      onRay.toArray(),
      onSegment.toArray(),
      queryRay.distanceSqToSegment(start, end)
    ];
  }
  result["Ray.prototype.distanceSqToSegment"] = [
    segmentGap(3, -1, 0, 4),
    segmentGap(3, 2, 0, 2),
    segmentGap(3, -4, 0, 2),
    segmentGap(-2, 0, 0, 2),
    segmentGap(-2, 3, 0, 2),
    segmentGap(-2, -3, 0, 2),
    segmentGap(2, 3, 4, 0),
    segmentGap(6, 3, -4, 0),
    segmentGap(4, 3, 0, 0),
    segmentGap(-1, -2, 3, 4)
  ];
  return result;
}
