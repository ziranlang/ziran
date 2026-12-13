import * as THREE from "three";

export function solids() {
  const result: any = {};
  const poly = new THREE.PolyhedronGeometry(
    [1, 0, 0, 0, 1, 0, 0, 0, 1],
    [0, 1, 2],
    2,
    1
  );
  const pos = poly.getAttribute("position");
  result.PolyhedronGeometry = [
    pos.count,
    Math.round(pos.getY(0) * 1000),
    Math.round(pos.getZ(1) * 1000),
    poly.getAttribute("uv").count
  ];
  const tetra = new THREE.TetrahedronGeometry(3, 1);
  const octa = new THREE.OctahedronGeometry(2, 0);
  const icosa = new THREE.IcosahedronGeometry(1, 1);
  const dodeca = new THREE.DodecahedronGeometry(4, 0);
  result.TetrahedronGeometry = [
    tetra.getAttribute("position").count,
    Math.round(tetra.getAttribute("position").getX(0) * 1000) || 0,
    tetra.getAttribute("normal").count
  ];
  result.OctahedronGeometry = [
    octa.getAttribute("position").count,
    octa.getAttribute("position").getY(0),
    Math.round(octa.getAttribute("normal").getZ(0) * 1000)
  ];
  result.IcosahedronGeometry = [
    icosa.getAttribute("position").count,
    Math.round(icosa.getAttribute("position").getZ(2) * 1000) || 0,
    Math.round(icosa.getAttribute("position").getX(0) * 1000)
  ];
  result.DodecahedronGeometry = [
    dodeca.getAttribute("position").count,
    Math.round(dodeca.getAttribute("position").getZ(0) * 1000) || 0,
    Math.round(dodeca.getAttribute("normal").getX(2) * 1000) || 0
  ];
  const lathe = new THREE.LatheGeometry(
    [new THREE.Vector2(1, -1), new THREE.Vector2(2, 0), new THREE.Vector2(1, 1)],
    8
  );
  const lindex: any = lathe.index;
  result.LatheGeometry = [
    lathe.getAttribute("position").getX(7),
    lathe.getAttribute("position").count,
    lindex.count,
    lathe.getAttribute("uv").getY(1)
  ];
  const capsule = new THREE.CapsuleGeometry(2, 4, 3, 8, 2);
  const cp = capsule.getAttribute("position");
  result.CapsuleGeometry = [
    cp.count,
    cp.getY(0),
    cp.getY(cp.count - 1),
    cp.getX(36),
    capsule.getAttribute("uv").getX(0)
  ];
  const torus = new THREE.TorusGeometry(2, 0.5, 4, 8);
  const ti: any = torus.getIndex();
  result.TorusGeometry = [
    torus.getAttribute("position").count,
    torus.getAttribute("position").getX(0),
    torus.getAttribute("position").getZ(9),
    ti.count,
    ti.getX(0)
  ];
  const knot = new THREE.TorusKnotGeometry(2, 0.5, 12, 6, 2, 3);
  const kp = knot.getAttribute("position");
  result.TorusKnotGeometry = [
    kp.count,
    Math.round(kp.getX(0) * 10000),
    Math.round(kp.getY(9) * 10000),
    Math.round(kp.getZ(23) * 10000)
  ];
  const path = new THREE.LineCurve3(
    new THREE.Vector3(1, 0, 0),
    new THREE.Vector3(1, 0, 8)
  );
  const tube = new THREE.TubeGeometry(path, 4, 2, 8);
  const tp = tube.getAttribute("position");
  const ix: any = tube.index;
  result.TubeGeometry = [tp.count, tp.getY(0), tp.getZ(36), tp.getX(2), ix.count];
  const square = new THREE.BufferGeometry()
    .setAttribute(
      "position",
      new THREE.Float32BufferAttribute([0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0], 3)
    )
    .setIndex([0, 1, 2, 0, 2, 3]);
  const edges = new THREE.EdgesGeometry(square);
  const wire = new THREE.WireframeGeometry(square);
  result.EdgesGeometry = [
    edges.getAttribute("position").count,
    edges.getAttribute("position").getX(1),
    edges.getAttribute("position").getY(2)
  ];
  result.WireframeGeometry = [
    wire.getAttribute("position").count,
    wire.getAttribute("position").getX(4),
    wire.getAttribute("position").getY(4)
  ];
  return result;
}
