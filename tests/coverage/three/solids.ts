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
  function inspect(name: string, geometry: any, fields: any) {
    result[name + ".instance.type"] = geometry.type;
    result[name + ".instance.parameters"] = fields;
  }
  inspect("PolyhedronGeometry", poly, poly.parameters);
  inspect("TetrahedronGeometry", tetra, tetra.parameters);
  inspect("OctahedronGeometry", octa, octa.parameters);
  inspect("IcosahedronGeometry", icosa, icosa.parameters);
  inspect("DodecahedronGeometry", dodeca, dodeca.parameters);
  inspect("LatheGeometry", lathe, [
    lathe.parameters.points[1].toArray(),
    lathe.parameters.segments,
    lathe.parameters.phiStart,
    lathe.parameters.phiLength
  ]);
  inspect("CapsuleGeometry", capsule, capsule.parameters);
  inspect("TorusGeometry", torus, torus.parameters);
  inspect("TorusKnotGeometry", knot, knot.parameters);
  inspect("TubeGeometry", tube, [
    tube.parameters.path === path,
    tube.parameters.radius,
    tube.parameters.closed,
    tube.parameters.tubularSegments,
    tube.parameters.radialSegments
  ]);
  inspect("EdgesGeometry", edges, [
    edges.parameters.geometry === square,
    edges.parameters.thresholdAngle
  ]);
  inspect("WireframeGeometry", wire, wire.parameters.geometry === square);
  const basis = (vectors: any[]) => [
    vectors.length,
    vectors[0].toArray().map((v: number) => v + 0),
    vectors[0] !== vectors[1]
  ];
  result["TubeGeometry.instance.tangents"] = basis(tube.tangents);
  result["TubeGeometry.instance.normals"] = basis(tube.normals);
  result["TubeGeometry.instance.binormals"] = basis(tube.binormals);
  tube.name = "rail";
  tube.userData.section = 3;
  const encoded: any = tube.toJSON();
  result["TubeGeometry.prototype.toJSON"] = [
    encoded.metadata,
    encoded.uuid === tube.uuid,
    encoded.name,
    encoded.userData,
    encoded.path,
    encoded.radius,
    encoded.tubularSegments
  ];
  const describe = (geometry: any) => {
    const attr = geometry.getAttribute("position");
    return [
      geometry.type,
      attr.count,
      Math.round(attr.getX(0) * 10000) + 0,
      Math.round(attr.getY(1) * 10000) + 0,
      geometry.index === null ? 0 : geometry.index.count
    ];
  };
  result["PolyhedronGeometry.fromJSON"] = describe(
    THREE.PolyhedronGeometry.fromJSON({
      vertices: poly.parameters.vertices,
      indices: poly.parameters.indices,
      details: 2,
      radius: 1.25
    })
  );
  result["TetrahedronGeometry.fromJSON"] = describe(
    THREE.TetrahedronGeometry.fromJSON({ radius: 2, detail: 2 })
  );
  result["OctahedronGeometry.fromJSON"] = describe(
    THREE.OctahedronGeometry.fromJSON({ radius: 3, detail: 1 })
  );
  result["IcosahedronGeometry.fromJSON"] = describe(
    THREE.IcosahedronGeometry.fromJSON({ radius: 4, detail: 0 })
  );
  result["DodecahedronGeometry.fromJSON"] = describe(
    THREE.DodecahedronGeometry.fromJSON({ radius: 1.5, detail: 1 })
  );
  result["LatheGeometry.fromJSON"] = describe(
    THREE.LatheGeometry.fromJSON({
      points: lathe.parameters.points,
      segments: 5,
      phiStart: 0.5,
      phiLength: 2
    })
  );
  result["CapsuleGeometry.fromJSON"] = describe(
    THREE.CapsuleGeometry.fromJSON({
      radius: 0.5,
      height: 2,
      capSegments: 3,
      radialSegments: 6,
      heightSegments: 2
    })
  );
  result["TorusGeometry.fromJSON"] = describe(
    THREE.TorusGeometry.fromJSON({
      radius: 1,
      tube: 0.5,
      radialSegments: 5,
      tubularSegments: 7,
      arc: Math.PI
    })
  );
  result["TorusKnotGeometry.fromJSON"] = describe(
    THREE.TorusKnotGeometry.fromJSON({
      radius: 3,
      tube: 0.75,
      tubularSegments: 12,
      radialSegments: 6,
      p: 3,
      q: 4
    })
  );
  const rail = THREE.TubeGeometry.fromJSON(encoded);
  result["TubeGeometry.fromJSON"] = [
    describe(rail),
    rail.parameters.path !== path,
    rail.parameters.path.getPoint(0.75).toArray()
  ];
  function duplicate(name: string, source: any, dest: any) {
    const rows = new THREE.Float32BufferAttribute([3, 4, 5, 6], 1).array;
    const data = new THREE.InterleavedBuffer(rows, 2);
    source.setAttribute("u", new THREE.InterleavedBufferAttribute(data, 1, 0));
    source.setAttribute("v", new THREE.InterleavedBufferAttribute(data, 1, 1));
    const returned = dest.copy(source);
    const u = dest.getAttribute("u"),
      v = dest.getAttribute("v");
    v.setX(1, 11);
    const original = source.getAttribute("position"),
      positions = dest.getAttribute("position");
    const x = positions.getX(0);
    positions.setX(0, 7);
    const index = dest.index;
    if (index !== null) {
      index.setX(0, 99);
    }
    result[name + ".prototype.copy"] = [
      returned === dest,
      dest.parameters !== source.parameters,
      positions !== original,
      x === original.getX(0),
      positions.getX(0),
      index === null || source.index.getX(0) !== 99,
      positions.count,
      u.data === v.data,
      u.array[3],
      rows[3],
      v.count,
      v.offset
    ];
  }
  duplicate("PolyhedronGeometry", poly, new THREE.PolyhedronGeometry());
  duplicate("LatheGeometry", lathe, new THREE.LatheGeometry());
  duplicate("CapsuleGeometry", capsule, new THREE.CapsuleGeometry());
  duplicate("TorusGeometry", torus, new THREE.TorusGeometry(1, 1, 3, 4));
  duplicate("TorusKnotGeometry", knot, new THREE.TorusKnotGeometry(1, 1, 3, 4));
  duplicate("TubeGeometry", tube, rail);
  duplicate("EdgesGeometry", edges, new THREE.EdgesGeometry());
  duplicate("WireframeGeometry", wire, new THREE.WireframeGeometry());
  function primitive(name: string, ctor: any, geometry: any) {
    const defaults = new ctor();
    inspect(name, geometry, [defaults.parameters, geometry.parameters]);
    const loaded = ctor.fromJSON(JSON.parse(JSON.stringify(geometry.parameters)));
    function snapshot(g: any) {
      g.computeBoundingBox();
      const values = (array: any) => Array.from(array, (x: any) => x + 0);
      return [
        g.type,
        g.parameters,
        values(g.getAttribute("position").array),
        values(g.getAttribute("normal").array),
        values(g.getAttribute("uv").array),
        values(g.getIndex().array),
        g.groups,
        values(g.boundingBox.min.toArray()),
        values(g.boundingBox.max.toArray())
      ];
    }
    result[name + ".fromJSON"] = [
      snapshot(geometry),
      snapshot(loaded),
      describe(ctor.fromJSON({}))
    ];
    if (name === "SphereGeometry") {
      result[name + ".fromJSON"].push(
        snapshot(ctor.fromJSON({ widthSegments: 4, heightSegments: 3 }))
      );
    }
    duplicate(name, geometry, defaults);
  }
  primitive("PlaneGeometry", THREE.PlaneGeometry, new THREE.PlaneGeometry(6, 4, 3, 2));
  primitive("BoxGeometry", THREE.BoxGeometry, new THREE.BoxGeometry(4, 5, 6, 2, 1, 3));
  primitive(
    "SphereGeometry",
    THREE.SphereGeometry,
    new THREE.SphereGeometry(2, 5, 3, 0.1, 5, 0.2, 2)
  );
  primitive(
    "CircleGeometry",
    THREE.CircleGeometry,
    new THREE.CircleGeometry(3, 5, 0.1, 3)
  );
  function radial(name: string, ctor: any, src: any) {
    const data = JSON.parse(JSON.stringify(src.parameters));
    const restored = ctor.fromJSON(data);
    result[name + ".fromJSON"] = [
      restored.type,
      restored.parameters,
      ctor.fromJSON({}).parameters
    ];
    const dst = new ctor();
    src.name = "open arc";
    const same = dst.copy(src) === dst;
    src.parameters.thetaStart = 9;
    const state = [same, dst.name, dst.parameters !== src.parameters, dst.parameters];
    if (name === "ConeGeometry") {
      result[name + ".fromJSON"].push(state);
    } else {
      result[name + ".prototype.copy"] = state;
    }
  }
  radial(
    "RingGeometry",
    THREE.RingGeometry,
    new THREE.RingGeometry(2, 4, 7, 2, 0.25, 4)
  );
  radial(
    "CylinderGeometry",
    THREE.CylinderGeometry,
    new THREE.CylinderGeometry(3, 2, 5, 8, 3, true, 0.5, 5)
  );
  radial(
    "ConeGeometry",
    THREE.ConeGeometry,
    new THREE.ConeGeometry(3, 4, 6, 2, true, 1, 3)
  );
  function contour(x: number) {
    const path = new THREE.Shape();
    path.moveTo(x, 0);
    path.lineTo(x + 2, 0);
    path.lineTo(x, 3);
    path.closePath();
    return path;
  }
  const first = contour(-4),
    second = contour(3);
  const lookup: any = {};
  lookup[first.uuid] = first;
  lookup[second.uuid] = second;
  function contours(name: string, ctor: any, cfg: any) {
    const shapes = [second, first];
    const src = new ctor(shapes, cfg),
      dst = new ctor(first);
    const option = name === "ShapeGeometry" ? "curveSegments" : "options";
    src.name = "islands";
    result[name + ".instance.type"] = src.type;
    result[name + ".instance.parameters"] = [
      src.parameters.shapes === shapes,
      src.parameters[option],
      dst.parameters.shapes === first,
      dst.parameters[option]
    ];
    const single = dst.toJSON();
    const id = dst.uuid;
    result[name + ".prototype.copy"] = [
      dst.copy(src) === dst,
      dst.uuid === id,
      dst.name,
      dst.parameters !== src.parameters,
      dst.parameters.shapes === shapes,
      dst.parameters[option] === cfg
    ];
    // Compare indexed and expanded buffers by the vertices the triangles use.
    function positions(g: any) {
      return g.attributes ? g.attributes.position.array : g.children[0].props.array;
    }
    function extent(g: any) {
      const points = positions(g);
      const indices = g.attributes
        ? g.index
          ? g.index.array
          : null
        : g.children[3].props.array;
      let left = Infinity,
        right = -Infinity,
        top = -Infinity;
      const count = indices ? indices.length : points.length / 3;
      for (let i = 0; i < count; i++) {
        const offset = 3 * (indices ? indices[i] : i);
        left = Math.min(left, points[offset]);
        right = Math.max(right, points[offset]);
        top = Math.max(top, points[offset + 2]);
      }
      return [count, left, right, top];
    }
    positions(src)[0] = 100;
    result[name + ".prototype.copy"].push(extent(dst));
    const json = dst.toJSON();
    result[name + ".prototype.toJSON"] = [
      json.metadata,
      json.type,
      json.name,
      json.uuid === id,
      json.shapes.length,
      json.shapes[0] === second.uuid,
      json.shapes[1] === first.uuid,
      json[option],
      single.shapes.length,
      single.shapes[0] === first.uuid
    ];
    const restored = ctor.fromJSON(JSON.parse(JSON.stringify(json)), lookup);
    result[name + ".fromJSON"] = [
      restored.type,
      restored.parameters.shapes.length,
      restored.parameters.shapes[0] === second,
      restored.parameters.shapes[1] === first,
      restored.parameters[option],
      restored.uuid !== id,
      extent(restored)
    ];
  }
  contours("ShapeGeometry", THREE.ShapeGeometry, 7);
  contours("ExtrudeGeometry", THREE.ExtrudeGeometry, { depth: 4, bevelEnabled: false });
  const islands = perforatedShapes();
  const flat = new THREE.ShapeGeometry(islands);
  const raised = new THREE.ExtrudeGeometry(islands, { depth: 4, bevelEnabled: false });
  const rounded = new THREE.ExtrudeGeometry(islands, {
    depth: 4,
    bevelThickness: 0.25,
    bevelSize: 0.125,
    bevelSegments: 2
  });
  result["ShapeGeometry.prototype.copy"].push(
    capSummary(new THREE.ShapeGeometry(first).copy(flat), 0, 0)
  );
  result["ExtrudeGeometry.prototype.copy"].push(
    capSummary(new THREE.ExtrudeGeometry(first).copy(raised), 0, 4),
    capSummary(rounded, -0.25, 4.25)
  );
  return result;
}

// A notched plate with two holes and a separate clockwise island with one.
export function perforatedShapes() {
  function ring(path: any, coords: number[]) {
    path.moveTo(coords[0], coords[1]);
    for (let i = 2; i < coords.length; i += 2) {
      path.lineTo(coords[i], coords[i + 1]);
    }
    path.closePath();
    return path;
  }
  const plate = ring(
    new THREE.Shape(),
    [0, 0, 12, 0, 12, 8, 8, 8, 8, 6, 6, 6, 6, 8, 0, 8]
  );
  plate.holes.push(ring(new THREE.Path(), [8, 2, 8, 4, 10, 4, 10, 2]));
  plate.holes.push(ring(new THREE.Path(), [1, 1, 4, 1, 4, 5, 1, 5]));
  const island = ring(new THREE.Shape(), [16, 0, 16, 8, 24, 8, 24, 0]);
  island.holes.push(ring(new THREE.Path(), [18, 2, 22, 2, 22, 6, 18, 6]));
  return [plate, island];
}

// Compare geometry independently of Earcut's choice of diagonals and whether
// the backend uses indexed or expanded triangles. Areas are doubled.
export function capSummary(g: any, low: number, high: number) {
  const p = g.attributes ? g.attributes.position.array : g.children[0].props.array;
  const ids = g.attributes
    ? g.index
      ? g.index.array
      : null
    : g.children[3].props.array;
  const count = ids ? ids.length : p.length / 3;
  const areas = [0, 0, 0, 0];
  let wrong = 0,
    covered = 0,
    walls = 0,
    volume6 = 0;
  const probes = [2, 3, 9, 3, 20, 4, 7, 7, 14, 4];
  for (let i = 0; i < count; i += 3) {
    const a = 3 * (ids ? ids[i] : i),
      b = 3 * (ids ? ids[i + 1] : i + 1),
      c = 3 * (ids ? ids[i + 2] : i + 2);
    const x = p[a],
      y = p[a + 1],
      z = p[a + 2];
    const dx = p[b] - x,
      dy = p[b + 1] - y,
      dz = p[b + 2] - z;
    const ex = p[c] - x,
      ey = p[c + 1] - y,
      ez = p[c + 2] - z;
    const nz = dx * ey - dy * ex;
    if (dz !== 0 || ez !== 0) {
      if (low === 0) {
        const nx = dy * ez - dz * ey,
          ny = dz * ex - dx * ez;
        walls += Math.sqrt(nx * nx + ny * ny + nz * nz);
        volume6 += x * nx + y * ny + z * nz;
      }
      continue;
    }
    const back = z === low && low !== high;
    if ((!back && z !== high) || (back ? nz >= 0 : nz <= 0)) {
      wrong++;
    }
    areas[(back ? 2 : 0) + (x >= 16 ? 1 : 0)] += nz;
    if (low === 0) {
      volume6 += z * nz;
    }
    for (let j = 0; j < probes.length; j += 2) {
      const u = probes[j] - x,
        v = probes[j + 1] - y;
      const one = dx * v - dy * u,
        two = u * ey - v * ex;
      if (one * nz >= 0 && two * nz >= 0 && (nz - one - two) * nz >= 0) {
        covered++;
      }
    }
  }
  return [areas, wrong, covered, walls, volume6];
}
