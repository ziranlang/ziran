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
  const custom: any = new THREE.Curve();
  custom.getPoint = (t: number) => new THREE.Vector2(3 * t, 4 * t);
  result.Curve = [custom.getPoints(4)[3].toArray(), custom.getLengths(4)];
  const line = new THREE.LineCurve(a, b);
  line.arcLengthDivisions = 4;
  const target = new THREE.Vector2();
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
  const shape = new THREE.ShapePath();
  shape.moveTo(2, 3).lineTo(0, 1).moveTo(4, 4).bezierCurveTo(3, 4, 7, 6, 8, 5);
  result.ShapePath = [
    shape.subPaths.length,
    shape.subPaths[1].getPoints(2)[1].toArray()
  ];
  result.ShapeUtils = [
    THREE.ShapeUtils.area([a, b, c]),
    THREE.ShapeUtils.isClockWise([a, b, c]),
    THREE.ShapeUtils.isClockWise([c, b, a])
  ];
  return result;
}
