import { THREE } from "./reference.ts";

export function curves() {
  const result: any = {};
  const a = new THREE.Vector2(0, 0),
    b = new THREE.Vector2(3, 4),
    c = new THREE.Vector2(3, -2),
    d = new THREE.Vector2(5, 1);
  const p = new THREE.Vector3(2, 0, 0),
    q = new THREE.Vector3(2, 3, 4),
    r = new THREE.Vector3(-1, 2, 3),
    s = new THREE.Vector3(3, 2, -1);
  const target = new THREE.Vector2();
  const custom: any = new THREE.Curve();
  result["Curve.prototype.getPoint"] = [
    custom.getPoint(0.5, target) === undefined,
    target.toArray()
  ];
  custom.getPoint = (t: number) => new THREE.Vector2(3 * t, 4 * t);
  result.Curve = [custom.getPoints(4)[3].toArray(), custom.getLengths(4)];
  const line = new THREE.LineCurve(a, b);
  line.arcLengthDivisions = 4;
  result.LineCurve = [
    line.getPoint(0.5, target) === target,
    target.toArray(),
    line.getLength(),
    line.getPointAt(0.2).toArray()
  ];
  const line3 = new THREE.LineCurve3(p, q);
  line3.arcLengthDivisions = 4;
  result.LineCurve3 = [line3.getPoint(0.25).toArray(), line3.getLength()];
  const quad = new THREE.QuadraticBezierCurve(a, b, c);
  quad.arcLengthDivisions = 10;
  const spaced = quad.getSpacedPoints(4);
  result.QuadraticBezierCurve = [
    quad.getPoint(0.25).toArray(),
    Math.round(spaced[1].x * 1e5),
    Math.round(spaced[3].y * 1e5)
  ];
  result.QuadraticBezierCurve3 = new THREE.QuadraticBezierCurve3(p, q, r)
    .getPoint(0.75)
    .toArray();
  result.CubicBezierCurve = new THREE.CubicBezierCurve(a, b, c, d)
    .getPoints(4)[3]
    .toArray();
  result.CubicBezierCurve3 = new THREE.CubicBezierCurve3(p, q, r, s)
    .getPoint(0.5)
    .toArray();
  const arc = new THREE.ArcCurve(3, 2, 4, 0.5, 2, true).getPoint(0.4);
  result.ArcCurve = [Math.round(arc.x * 1e5), Math.round(arc.y * 1e5)];
  const ellipse = new THREE.EllipseCurve(
    1,
    2,
    4,
    1,
    0,
    Math.PI * 2,
    false,
    0.75
  ).getPoint(0.625);
  result.EllipseCurve = [Math.round(ellipse.x * 1e5), Math.round(ellipse.y * 1e5)];
  const spline = new THREE.SplineCurve([a, b, c, d]);
  result.SplineCurve = [
    spline.getPoint(0.125).toArray(),
    spline.getPoint(0.5).toArray()
  ];
  const cat = new THREE.CatmullRomCurve3([p, q, r, s]);
  const mid = cat.getPoint(0.45);
  cat.closed = true;
  const seam = cat.getPoint(0.85);
  result.CatmullRomCurve3 = [
    Math.round(mid.x * 1e5),
    Math.round(mid.y * 1e5),
    Math.round(mid.z * 1e5),
    Math.round(seam.z * 1e5)
  ];
  const chain = new THREE.CurvePath();
  const line2 = new THREE.LineCurve(b, c);
  line2.arcLengthDivisions = 4;
  chain.add(line);
  chain.add(line2);
  result.CurvePath = [
    chain.getCurveLengths(),
    chain.getPoint(0.5).toArray(),
    chain.getPoints().length
  ];
  const path = new THREE.Path();
  path.moveTo(1, 2).lineTo(4, 2).quadraticCurveTo(8, 5, 4, 8);
  path.closePath();
  const points = path.getPoints(4);
  result.Path = [
    path.curves.length,
    points.length,
    points[3].toArray(),
    points[points.length - 1].toArray()
  ];
  const compound = new THREE.ShapePath();
  const emptyShapes = compound.toShapes(false).length;
  compound.moveTo(0, 0).lineTo(0, 6).lineTo(6, 6).lineTo(6, 0);
  compound.moveTo(10, 0).lineTo(10, 6).lineTo(16, 6).lineTo(16, 0);
  compound.moveTo(1, 1).lineTo(4, 1).lineTo(1, 4);
  const contours = compound.toShapes(false),
    reversed = compound.toShapes(true);
  const contourOnly = new THREE.ShapePath().moveTo(1, 1).lineTo(3, 1).lineTo(3, 2);
  result["ShapePath.prototype.toShapes"] = [
    emptyShapes,
    contourOnly.toShapes(false).length,
    contours.length,
    contours[0].curves === compound.subPaths[0].curves,
    contours[0].holes[0] === compound.subPaths[2],
    contours[1].holes.length,
    contours[0].holes[0].getLength(),
    reversed.length,
    reversed[0].holes.length
  ];
  result["ShapePath.instance.color"] = [
    compound.color.getHex(),
    compound.color.setRGB(0.25, 0.5, 1).toArray(),
    contourOnly.color.toArray()
  ];
  const shape = new THREE.ShapePath();
  shape.moveTo(2, 3).lineTo(0, 1).moveTo(4, 4).bezierCurveTo(3, 4, 7, 6, 8, 5);
  result.ShapePath = [
    shape.subPaths.length,
    shape.subPaths[1].getPoints(2)[1].toArray()
  ];
  function polygon(points: number[][]) {
    return points.map((p) => new THREE.Vector2(p[0], p[1]));
  }
  const outerRing = polygon([
    [0, 0],
    [8, 0],
    [8, 8],
    [0, 8],
    [0, 0]
  ]);
  const innerRing = polygon([
    [2, 2],
    [2, 4],
    [4, 4],
    [4, 2],
    [2, 2]
  ]);
  const notch = polygon([
    [0, 0],
    [0, 5],
    [2, 5],
    [2, 2],
    [5, 2],
    [5, 0]
  ]);
  result["ShapeUtils.triangulateShape"] = [
    THREE.ShapeUtils.triangulateShape(outerRing, [innerRing]),
    outerRing.length,
    innerRing.length,
    THREE.ShapeUtils.triangulateShape(outerRing, [
      polygon([
        [5, 5],
        [5, 7],
        [7, 7],
        [7, 5]
      ]),
      innerRing
    ]),
    THREE.ShapeUtils.triangulateShape(notch, []),
    THREE.ShapeUtils.triangulateShape(notch.reverse(), []),
    THREE.ShapeUtils.triangulateShape(
      polygon([
        [0, 0],
        [1, 0],
        [2, 0]
      ]),
      []
    )
  ];
  result.ShapeUtils = [
    THREE.ShapeUtils.area([a, b, c]),
    THREE.ShapeUtils.isClockWise([a, b, c]),
    THREE.ShapeUtils.isClockWise([c, b, a])
  ];
  // Test each constructor's own members. The base sampling methods use a
  // custom curve so that stale arc-length tables are observable.
  const coordinates = (v: any) =>
    v.toArray().map((n: number) => Math.round(n * 1e9) + 0);
  const samples = (points: any[]) => points.map((point: any) => point.toArray());
  result["Curve.instance.type"] = custom.type;
  result["Curve.instance.arcLengthDivisions"] = [
    custom.arcLengthDivisions,
    custom.getLengths().length
  ];
  custom.arcLengthDivisions = 4;
  result["Curve.prototype.getLengths"] = custom.getLengths();
  result["Curve.instance.cacheArcLengths"] = [
    custom.cacheArcLengths === custom.getLengths(),
    custom.cacheArcLengths.slice()
  ];
  result["Curve.prototype.getLength"] = custom.getLength();
  result["Curve.prototype.getPoints"] = samples(custom.getPoints(4));
  result["Curve.prototype.getSpacedPoints"] = samples(custom.getSpacedPoints(2));
  result["Curve.prototype.getPointAt"] = custom.getPointAt(0.75).toArray();
  result["Curve.prototype.getUtoTmapping"] = [
    custom.getUtoTmapping(0.5),
    custom.getUtoTmapping(0, 1.25)
  ];
  result["Curve.prototype.getTangent"] = coordinates(custom.getTangent(0.5));
  custom.getPoint = (t: number) => new THREE.Vector2(0, 8 * t);
  result["Curve.prototype.updateArcLengths"] = [
    custom.updateArcLengths() === undefined,
    custom.getLengths()
  ];
  result["Curve.prototype.getTangentAt"] = coordinates(custom.getTangentAt(0.125));
  const baseCopy: any = new THREE.Curve();
  result["Curve.prototype.copy"] = [
    baseCopy.copy(custom) === baseCopy,
    baseCopy.arcLengthDivisions
  ];
  const snapshot = custom.clone();
  result["Curve.prototype.clone"] = [snapshot !== custom, snapshot.arcLengthDivisions];
  result["Curve.prototype.toJSON"] = custom.toJSON();
  baseCopy.arcLengthDivisions = 15;
  result["Curve.prototype.fromJSON"] = [
    baseCopy.fromJSON(custom.toJSON()) === baseCopy,
    baseCopy.arcLengthDivisions
  ];
  function roundTrip(type: string, curve: any) {
    const json = curve.toJSON();
    result[type + ".prototype.toJSON"] = json;
    const restored = curve.clone();
    restored.arcLengthDivisions = 9;
    if (restored.v1) {
      restored.v1.x += 3;
    }
    if (restored.points) {
      restored.points[0].y += 5;
    }
    if (type === "EllipseCurve") {
      restored.xRadius += 2;
    }
    const before = coordinates(restored.getPoint(0.25));
    result[type + ".prototype.copy"] = [
      before,
      restored.copy(curve) === restored,
      coordinates(restored.getPoint(0.25)),
      restored.arcLengthDivisions
    ];
    if (restored.v1) {
      restored.v1.y += 12;
    }
    if (restored.points) {
      restored.points[0].x -= 7;
    }
    if (type === "EllipseCurve") {
      restored.yRadius -= 4;
    }
    result[type + ".prototype.fromJSON"] = [
      restored.fromJSON(json) === restored,
      coordinates(restored.getPoint(0.125)),
      coordinates(curve.getPoint(0.125))
    ];
  }
  function identify(type: string, curve: any) {
    if (type !== "ArcCurve") {
      roundTrip(type, curve);
    }
    result[type + ".instance.type"] = curve.type;
    result[type + ".instance.is" + type] = curve["is" + type];
  }
  function controlPoints(type: string, curve: any, first: number, last: number) {
    identify(type, curve);
    for (let i = first; i <= last; i++) {
      result[type + ".instance.v" + i] = curve["v" + i].toArray();
    }
    const out = curve.v1.clone();
    result[type + ".prototype.getPoint"] = [
      curve.getPoint(0.25, out) === out,
      out.toArray(),
      curve.getPoint(1).toArray()
    ];
  }
  function segment(type: string, curve: any) {
    controlPoints(type, curve, 1, 2);
    result[type + ".prototype.getPointAt"] = [
      curve.getPointAt(0).toArray(),
      curve.getPointAt(0.75).toArray()
    ];
    const dir = curve.v1.clone();
    result[type + ".prototype.getTangentAt"] = [
      curve.getTangentAt(0.5, dir) === dir,
      coordinates(dir)
    ];
    result[type + ".prototype.getTangent"] = [
      coordinates(curve.getTangent(0)),
      coordinates(curve.getTangent(0.75))
    ];
  }
  segment("LineCurve", line);
  segment("LineCurve3", line3);
  controlPoints("QuadraticBezierCurve", quad, 0, 2);
  controlPoints(
    "QuadraticBezierCurve3",
    new THREE.QuadraticBezierCurve3(p, q, r),
    0,
    2
  );
  controlPoints("CubicBezierCurve", new THREE.CubicBezierCurve(a, b, c, d), 0, 3);
  controlPoints("CubicBezierCurve3", new THREE.CubicBezierCurve3(p, q, r, s), 0, 3);
  identify("ArcCurve", new THREE.ArcCurve(4, -1, 3));
  const oval: any = new THREE.EllipseCurve(4, -1, 3, 2, 0.25, 1.25, true, 0.5);
  identify("EllipseCurve", oval);
  for (const key of [
    "aX",
    "aY",
    "xRadius",
    "yRadius",
    "aStartAngle",
    "aEndAngle",
    "aClockwise",
    "aRotation"
  ]) {
    result["EllipseCurve.instance." + key] = oval[key];
  }
  result["EllipseCurve.prototype.getPoint"] = [
    coordinates(oval.getPoint(0)),
    coordinates(oval.getPoint(0.5))
  ];
  identify("SplineCurve", spline);
  result["SplineCurve.instance.points"] = samples(spline.points);
  result["SplineCurve.prototype.getPoint"] = [
    spline.getPoint(0.25).toArray(),
    spline.getPoint(1).toArray()
  ];
  identify("CatmullRomCurve3", cat);
  const open = new THREE.CatmullRomCurve3([p, q, r, s], false, "catmullrom", 0.25);
  result["CatmullRomCurve3.instance.points"] = samples(open.points);
  result["CatmullRomCurve3.instance.closed"] = [cat.closed, open.closed];
  result["CatmullRomCurve3.instance.curveType"] = [cat.curveType, open.curveType];
  result["CatmullRomCurve3.instance.tension"] = [cat.tension, open.tension];
  result["CatmullRomCurve3.prototype.getPoint"] = [
    coordinates(cat.getPoint(0.75)),
    coordinates(open.getPoint(0.5))
  ];
  result["CurvePath.instance.type"] = chain.type;
  result["CurvePath.instance.curves"] = chain.curves.map((curve: any) => curve.type);
  result["CurvePath.instance.autoClose"] = [chain.autoClose, chain.getPoints().length];
  result["CurvePath.prototype.getCurveLengths"] = chain.getCurveLengths();
  result["CurvePath.prototype.getLength"] = chain.getLength();
  result["CurvePath.prototype.getPoint"] = [
    chain.getPoint(0).toArray(),
    chain.getPoint(1).toArray()
  ];
  result["CurvePath.prototype.getPoints"] = samples(chain.getPoints(3));
  result["CurvePath.prototype.getSpacedPoints"] = samples(chain.getSpacedPoints(2));
  chain.add(new THREE.LineCurve(c, d));
  result["CurvePath.prototype.add"] = [
    chain.curves.length,
    chain.getPoint(1).toArray()
  ];
  chain.closePath();
  result["CurvePath.prototype.closePath"] = [
    chain.curves.length,
    chain.getPoint(1).toArray()
  ];
  function draw(type: string, contour: any) {
    result[type + ".instance.type"] = contour.type;
    const key = type + ".prototype.";
    const current = () => (type === "Path" ? contour : contour.currentPath);
    result[key + "moveTo"] = [
      contour.moveTo(3, 4) === contour,
      current().currentPoint.toArray()
    ];
    result[key + "lineTo"] = [
      contour.lineTo(6, -1) === contour,
      samples(current().getPoints(2))
    ];
    result[key + "quadraticCurveTo"] = [
      contour.quadraticCurveTo(4, 3, 0, 2) === contour,
      samples(current().getPoints(2))
    ];
    result[key + "bezierCurveTo"] = [
      contour.bezierCurveTo(4, 6, 5, 2, 3, 1) === contour,
      samples(current().getPoints(2))
    ];
  }
  draw("Path", path);
  draw("ShapePath", shape);
  result["Path.instance.currentPoint"] = path.currentPoint.toArray();
  result["ShapePath.instance.currentPath"] = shape.currentPath === shape.subPaths[2];
  result["ShapePath.instance.subPaths"] = shape.subPaths.map((segment: any) =>
    segment.currentPoint.toArray()
  );
  result["ShapeUtils.area"] = [
    THREE.ShapeUtils.area([a, b, c, d]),
    THREE.ShapeUtils.area([d, c, b, a])
  ];
  result["ShapeUtils.isClockWise"] = [
    THREE.ShapeUtils.isClockWise([a, b, c, d]),
    THREE.ShapeUtils.isClockWise([d, c, b, a])
  ];
  const panel = new THREE.Shape([
    new THREE.Vector2(0, 0),
    new THREE.Vector2(10, 0),
    new THREE.Vector2(10, 8)
  ]);
  panel.quadraticCurveTo(5, 10, 0, 8);
  panel.closePath();
  const cutout = new THREE.Path();
  cutout.moveTo(1, 1).lineTo(1, 4).quadraticCurveTo(5, 4, 4, 1);
  cutout.closePath();
  const slot = new THREE.Path();
  slot.moveTo(7, 2).lineTo(7, 3).lineTo(8, 3).lineTo(8, 2);
  slot.closePath();
  const emptyHoles = panel.getPointsHoles(3);
  panel.holes.push(cutout, slot);
  result["Shape.instance.type"] = panel.type;
  result["Shape.instance.uuid"] = [
    panel.uuid.length,
    panel.uuid[14],
    "89ab".includes(panel.uuid[19]),
    panel.uuid !== panel.clone().uuid
  ];
  result["Shape.instance.holes"] = [
    emptyHoles,
    panel.holes.length,
    panel.holes[1] === slot
  ];
  result["Shape.prototype.getPointsHoles"] = panel.getPointsHoles(2).map(samples);
  const extracted = panel.extractPoints(4);
  result["Shape.prototype.extractPoints"] = [
    samples(extracted.shape),
    extracted.holes.map(samples)
  ];
  const replica = new THREE.Shape();
  const identity = replica.uuid;
  const copied = replica.copy(panel);
  replica.holes[0].lineTo(9, 9);
  replica.lineTo(12, 12);
  result["Shape.prototype.copy"] = [
    copied === replica,
    replica.uuid === identity,
    replica.holes[0] !== cutout,
    replica.curves[0] !== panel.curves[0],
    replica.holes[0].curves[0] !== cutout.curves[0],
    samples(replica.getPoints(2)),
    samples(panel.getPoints(2)),
    replica.getPointsHoles(2).map(samples),
    panel.getPointsHoles(2).map(samples)
  ];
  const encodedShape = panel.toJSON();
  const restoredShape = new THREE.Shape();
  restoredShape.holes.push(slot);
  const decoded = restoredShape.fromJSON(encodedShape);
  result["Shape.prototype.fromJSON"] = [
    decoded === restoredShape,
    restoredShape.uuid === panel.uuid,
    restoredShape.currentPoint.toArray(),
    restoredShape.holes[1] !== slot,
    samples(restoredShape.getPoints(2)),
    restoredShape.getPointsHoles(2).map(samples)
  ];
  // Check the random UUID by identity, then compare the full deterministic payload.
  const preserved = encodedShape.uuid === panel.uuid;
  encodedShape.uuid = "";
  result["Shape.prototype.toJSON"] = [preserved, encodedShape];
  const framePath = new THREE.CubicBezierCurve3(p, q, r, s);
  const frame = framePath.computeFrenetFrames(5, false);
  const ring = new THREE.CatmullRomCurve3(
    [p, q, r, s],
    true,
    "catmullrom",
    0.5
  ).computeFrenetFrames(8, true);
  result["Curve.prototype.computeFrenetFrames"] = [
    frame.tangents.length,
    coordinates(frame.tangents[2]),
    coordinates(frame.normals[3]),
    coordinates(frame.binormals[4]),
    coordinates(ring.normals[3]),
    coordinates(ring.binormals[8])
  ];
  const linked = new THREE.Path();
  result["Path.prototype.setFromPoints"] = [
    linked.setFromPoints([a, b, c]) === linked,
    samples(linked.getPoints())
  ];
  linked.splineThru([d, b]);
  result["Path.prototype.splineThru"] = [
    linked.currentPoint.toArray(),
    linked.curves.length,
    coordinates(linked.curves[2].getPoint(0.5))
  ];
  shape.splineThru([b, c]);
  result["ShapePath.prototype.splineThru"] = [
    shape.currentPath?.currentPoint.toArray(),
    shape.currentPath?.curves.length
  ];
  const outline = () => [
    coordinates(linked.currentPoint),
    linked.curves.length,
    coordinates(linked.curves[linked.curves.length - 1].getPoint(0.5))
  ];
  linked.arc(1, 2, 3, 0, Math.PI / 2, false);
  result["Path.prototype.arc"] = outline();
  linked.absarc(-2, 1, 2, Math.PI / 2, Math.PI, true);
  result["Path.prototype.absarc"] = outline();
  linked.ellipse(0, 1, 3, 2, 0, 2, true, 0.5);
  result["Path.prototype.ellipse"] = outline();
  linked.absellipse(4, 6, 2, 3, 0.5, 1.5, false, 0.25);
  result["Path.prototype.absellipse"] = outline();
  const track = new THREE.CurvePath();
  const change = new THREE.LineCurve(new THREE.Vector2(0, 0), new THREE.Vector2(3, 4));
  track.add(change);
  const prior = track.getLength();
  change.v2.set(6, 8);
  const cached = track.getCurveLengths();
  const dirty: any = change;
  const initial = dirty.needsUpdate;
  dirty.needsUpdate = true;
  const revised = change.getLength();
  const stale = track.getLength();
  const reused = cached === track.getCurveLengths();
  track.updateArcLengths();
  result["Curve.instance.needsUpdate"] = [
    initial,
    revised,
    dirty.needsUpdate,
    (track as any).needsUpdate
  ];
  result["CurvePath.prototype.updateArcLengths"] = [
    prior,
    stale,
    reused,
    cached === track.getCurveLengths(),
    track.getLength()
  ];
  const stepped = new THREE.CurvePath();
  stepped.add(new THREE.LineCurve(new THREE.Vector2(), new THREE.Vector2(2, 0)));
  const beforeAdd = stepped.getLength();
  stepped.add(new THREE.LineCurve(new THREE.Vector2(8, 0), new THREE.Vector2(8, 0)));
  stepped.add(new THREE.LineCurve(new THREE.Vector2(8, 0), new THREE.Vector2(8, 2)));
  result["CurvePath.prototype.getPoint"].push(
    beforeAdd,
    stepped.getPoint(0.5, target) === target,
    target.toArray(),
    stepped.getPoint(0.75).toArray()
  );
  function persist(name: string, original: any, dest: any) {
    const json = original.toJSON();
    result[name + ".prototype.toJSON"] = json;
    const cloned = original.clone();
    cloned.curves[0].v1.x += 4;
    result[name + ".prototype.copy"] = [
      cloned.copy(original) === cloned,
      cloned.curves[0] !== original.curves[0],
      cloned.curves[0].v1.toArray(),
      original.curves[0].v1.toArray()
    ];
    result[name + ".prototype.fromJSON"] = [
      dest.fromJSON(json) === dest,
      dest.curves.length,
      dest.curves[0].v2.toArray(),
      name === "Path" ? dest.currentPoint.toArray() : dest.autoClose
    ];
  }
  persist("CurvePath", chain, new THREE.CurvePath());
  persist("Path", path, new THREE.Path());
  return result;
}
