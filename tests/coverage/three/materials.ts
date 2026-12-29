import { THREE } from "./reference.ts";

export function materials() {
  const result: any = {};
  const orange = new THREE.Color("#f80"),
    pink = new THREE.Color("HotPink");
  const mixed = orange.clone().lerp(pink, 0.35);
  result.Color = [
    orange.getHexString(),
    pink.getHex(),
    mixed.getHexString(),
    Math.round(mixed.g * 1e6),
    mixed.equals(orange)
  ];
  const display = new THREE.Color(0.25, 0.5, 0.75);
  const linear = THREE.ColorManagement.colorSpaceToWorking(
    display,
    THREE.SRGBColorSpace
  );
  const converted = THREE.ColorManagement.workingToColorSpace(
    linear.clone(),
    THREE.SRGBColorSpace
  );
  result.ColorManagement = [
    linear === display,
    Math.round(linear.g * 1e6),
    Math.round(converted.b * 1e6),
    THREE.ColorManagement.workingColorSpace
  ];
  const fog = new THREE.Fog("#f80", 2, 16),
    copy = fog.clone();
  fog.color.set(0x321234);
  result.Fog = [copy.near, copy.far, copy.color.getHex(), fog.color.getHex()];
  const exp = new THREE.FogExp2(0x122436, 0.013);
  const expCopy = exp.clone();
  exp.density = 0.5;
  result.FogExp2 = [expCopy.color.getHexString(), expCopy.density, exp.density];
  const uniform = new THREE.Uniform(new THREE.Vector3(2, 3, 4));
  const backup = uniform.clone();
  uniform.value.setScalar(7);
  result.Uniform = [
    backup.value.toArray(),
    uniform.value.x,
    backup.value !== uniform.value
  ];
  const group = new THREE.UniformsGroup()
    .setName("Frame")
    .setUsage(THREE.DynamicDrawUsage)
    .add(uniform)
    .add(backup);
  group.remove(backup);
  const groupCopy = group.clone();
  uniform.value.setScalar(9);
  result.UniformsGroup = [
    groupCopy.name,
    groupCopy.usage,
    groupCopy.uniforms.length,
    groupCopy.uniforms[0].value.z
  ];
  const source = {
    tint: { value: pink },
    weights: { value: [1, 2] },
    speed: { value: 0.5 }
  };
  const combined = THREE.UniformsUtils.merge([source, { speed: { value: 0.75 } }]);
  combined.weights.value[0] = 12;
  combined.tint.value.set(0);
  result.UniformsUtils = [
    source.weights.value[0],
    source.tint.value.getHexString(),
    combined.speed.value
  ];
  const defaults = THREE.UniformsUtils.merge([
    THREE.UniformsLib.common,
    THREE.UniformsLib.fog
  ]);
  defaults.diffuse.value.set(0);
  result.UniformsLib = [
    defaults.opacity.value,
    defaults.fogFar.value,
    defaults.fogDensity.value,
    defaults.mapTransform.value.elements,
    THREE.UniformsLib.common.diffuse.value.getHexString()
  ];
  const base = new THREE.Material();
  let disposed = 0;
  base.addEventListener("dispose", () => {
    disposed += 1;
  });
  base.setValues({ transparent: true, opacity: 0.7, depthWrite: false });
  const baseCopy = base.clone();
  base.dispose();
  result.Material = [
    baseCopy.transparent,
    baseCopy.opacity,
    baseCopy.depthWrite,
    disposed
  ];
  const phong = new THREE.MeshPhongMaterial({ shininess: 78, specular: 0x446677 });
  const gloss = phong.clone();
  phong.specular.set(0);
  result.MeshPhongMaterial = [
    gloss.specular.getHexString(),
    gloss.shininess,
    phong.specular.getHex()
  ];
  const glass = new THREE.MeshPhysicalMaterial({ transmission: 0.75, roughness: 0.2 });
  glass.setValues({ ior: 1.42, clearcoat: 0.5 });
  const coating = glass.clone();
  result.MeshPhysicalMaterial = [
    coating.transmission,
    coating.ior,
    coating.clearcoat,
    coating.roughness,
    coating.clearcoatNormalScale.toArray()
  ];
  const depth = new THREE.MeshDepthMaterial({ wireframe: true });
  depth.setValues({ displacementScale: 3 });
  result.MeshDepthMaterial = [
    depth.clone().depthPacking,
    depth.wireframe,
    depth.displacementScale
  ];
  const distance = new THREE.MeshDistanceMaterial({ displacementBias: -3 });
  distance.setValues({ displacementScale: 0.5 });
  result.MeshDistanceMaterial = [
    distance.clone().displacementBias,
    distance.displacementScale
  ];
  const cap = new THREE.MeshMatcapMaterial({ color: "#334455", bumpScale: 0.8 });
  cap.normalScale.set(3, 4);
  const capCopy = cap.clone();
  cap.normalScale.setScalar(9);
  result.MeshMatcapMaterial = [
    capCopy.color.getHex(),
    capCopy.bumpScale,
    capCopy.normalScale.toArray()
  ];
  const norm = new THREE.MeshNormalMaterial({ flatShading: true });
  norm.normalScale.multiplyScalar(2);
  result.MeshNormalMaterial = [
    norm.clone().normalScale.toArray(),
    norm.flatShading,
    norm.wireframe
  ];
  const toon = new THREE.MeshToonMaterial({ emissive: 0x123400, emissiveIntensity: 3 });
  toon.emissive.multiplyScalar(0.5);
  result.MeshToonMaterial = [
    toon.clone().emissive.getHexString(),
    toon.emissiveIntensity
  ];
  const ink = new THREE.LineBasicMaterial({ color: "#336699", linewidth: 2 });
  ink.setValues({ linecap: "square" });
  result.LineBasicMaterial = [
    ink.clone().color.getHexString(),
    ink.linewidth,
    ink.linecap,
    ink.linejoin
  ];
  const dash = new THREE.LineDashedMaterial({ scale: 2, dashSize: 5 });
  dash.setValues({ gapSize: 0.8 });
  result.LineDashedMaterial = [dash.clone().dashSize, dash.gapSize, dash.scale];
  const points = new THREE.PointsMaterial({ size: 5 });
  points.setValues({ sizeAttenuation: false });
  result.PointsMaterial = [points.clone().size, points.sizeAttenuation];
  const shadow = new THREE.ShadowMaterial({ opacity: 0.4 });
  shadow.color.set("#234");
  result.ShadowMaterial = [
    shadow.clone().color.getHexString(),
    shadow.opacity,
    shadow.transparent
  ];
  const sprite = new THREE.SpriteMaterial({ rotation: 1.25 });
  sprite.color.set("blue");
  result.SpriteMaterial = [
    sprite.clone().rotation,
    sprite.color.getHexString(),
    sprite.transparent,
    sprite.sizeAttenuation
  ];
  const shader = new THREE.ShaderMaterial({
    uniforms: { ink: { value: orange } },
    vertexShader: "void main(){gl_Position=vec4(0.0);}",
    fragmentShader: "void main(){gl_FragColor=vec4(1.0);}"
  });
  const shaderCopy = shader.clone();
  shader.uniforms.ink.value.set("blue");
  result.ShaderMaterial = [
    shaderCopy.uniforms.ink.value.getHex(),
    shader.uniforms.ink.value.getHex(),
    shaderCopy.vertexShader
  ];
  const raw = new THREE.RawShaderMaterial({
    uniforms: { a: { value: 9 } },
    fragmentShader: "void main(){gl_FragColor=vec4(0.5);}"
  });
  const rawCopy = raw.clone();
  raw.uniforms.a.value = 1;
  result.RawShaderMaterial = [
    rawCopy.uniforms.a.value,
    raw.uniforms.a.value,
    rawCopy.fragmentShader,
    rawCopy.type
  ];
  // Capture original fields, apply changes through the public API, then
  // compare both the original and an independent material copy.
  const compareSettings = (name: string, material: any, updates: any) => {
    const keys = Object.keys(updates);
    const before: any = {};
    for (let index = 0; index < keys.length; index++) {
      const key = keys[index];
      before[key] = material[key];
    }
    material.setValues(updates);
    const duplicate = material.clone();
    for (let index = 0; index < keys.length; index++) {
      const key = keys[index];
      result[name + ".instance." + key] = [before[key], material[key], duplicate[key]];
    }
  };
  const maps = (name: string, material: any, slots: string[]) => {
    const surface = new THREE.Texture({ width: 12, height: 3 });
    const values: any = {};
    const empty: any = {};
    for (let i = 0; i < slots.length; i++) {
      const key = slots[i];
      empty[key] = material[key] === null;
      values[key] = surface;
    }
    material.setValues(values);
    const duplicate = material.clone();
    for (let i = 0; i < slots.length; i++) {
      const key = slots[i];
      const applied = material[key] === surface;
      material[key] = null;
      result[name + ".instance." + key] = [
        empty[key],
        applied,
        duplicate[key] === surface,
        duplicate[key] !== material[key]
      ];
    }
  };
  const settings = new THREE.Material();
  compareSettings("Material", settings, {
    name: "cloud",
    side: THREE.DoubleSide,
    blending: THREE.CustomBlending,
    blendSrc: THREE.OneFactor,
    blendDst: THREE.ZeroFactor,
    blendEquation: THREE.SubtractEquation,
    blendSrcAlpha: THREE.SrcAlphaFactor,
    blendDstAlpha: THREE.OneMinusSrcAlphaFactor,
    blendEquationAlpha: THREE.AddEquation,
    blendAlpha: 0.25,
    opacity: 0.875,
    transparent: true,
    vertexColors: true,
    alphaHash: true,
    alphaToCoverage: true,
    premultipliedAlpha: true,
    depthFunc: THREE.GreaterDepth,
    depthTest: false,
    depthWrite: false,
    stencilWrite: true,
    stencilRef: 2,
    stencilWriteMask: 0x70,
    stencilFuncMask: 0x0f,
    stencilFunc: THREE.NotEqualStencilFunc,
    stencilFail: THREE.ZeroStencilOp,
    stencilZFail: THREE.IncrementStencilOp,
    stencilZPass: THREE.ReplaceStencilOp,
    colorWrite: false,
    clipIntersection: true,
    clipShadows: true,
    shadowSide: THREE.BackSide,
    precision: "mediump",
    polygonOffset: true,
    polygonOffsetFactor: 1.25,
    polygonOffsetUnits: 3,
    dithering: true,
    forceSinglePass: true,
    allowOverride: false,
    toneMapped: false,
    visible: false
  });
  result["Material.prototype.setValues"] = [
    baseCopy.opacity,
    baseCopy.transparent,
    baseCopy.depthWrite
  ];
  result["Material.prototype.dispose"] = disposed;
  result["Material.instance.id"] = [
    Number.isInteger((base as any).id),
    (base as any).id < (baseCopy as any).id,
    (settings as any).id !== (base as any).id
  ];
  result["Material.instance.type"] = settings.type;
  result["Material.instance.isMaterial"] = settings.isMaterial;
  result["Material.instance.uuid"] = [base.uuid.length, base.uuid !== baseCopy.uuid];
  const v0 = settings.version;
  settings.needsUpdate = false;
  const vf = settings.version;
  settings.needsUpdate = true;
  result["Material.prototype.needsUpdate"] = [v0, vf, settings.version];
  const changes = [settings.version];
  settings.alphaTest = 0.25;
  changes.push(settings.version);
  settings.alphaTest = 0.875;
  changes.push(settings.version);
  settings.alphaTest = 0;
  changes.push(settings.version);
  settings.setValues({ alphaTest: 0.5 });
  result["Material.prototype.alphaTest"] = [
    changes,
    settings.alphaTest,
    settings.version
  ];
  settings.blendColor.set(0x802014);
  settings.userData.details = { scale: [5, 6] };
  settings.clippingPlanes = [new THREE.Plane(new THREE.Vector3(1, 0, 0), 7)];
  const planeClone = settings.clippingPlanes[0].clone();
  const planeCopy = new THREE.Plane();
  const planeNormal = planeCopy.normal;
  const assignedPlane = planeCopy.copy(settings.clippingPlanes[0]);
  const settingsClone = settings.clone();
  const restored = new THREE.Material();
  result["Material.prototype.copy"] = [
    restored.copy(settings) === restored,
    restored.name,
    restored.alphaTest,
    restored.uuid !== settings.uuid
  ];
  result["Material.prototype.clone"] = [
    settingsClone !== settings,
    (settingsClone as any).id !== (settings as any).id,
    settingsClone.opacity,
    settingsClone.alphaTest
  ];
  result["Material.instance.version"] = [
    settings.version,
    settingsClone.version,
    restored.version
  ];
  settings.blendColor.set(0);
  settings.userData.details.scale[0] = 11;
  settings.clippingPlanes[0].normal.set(0, 1, 0);
  result["Plane.prototype.clone"] = [
    planeClone.normal !== settings.clippingPlanes[0].normal,
    planeClone.normal.toArray(),
    planeClone.constant
  ];
  result["Plane.prototype.copy"] = [
    assignedPlane === planeCopy,
    planeCopy.normal === planeNormal,
    planeCopy.normal.toArray(),
    planeCopy.constant
  ];
  result["Material.instance.blendColor"] = [
    settingsClone.blendColor.getHex(),
    settings.blendColor.getHex(),
    restored.blendColor !== settings.blendColor
  ];
  result["Material.instance.userData"] = [
    settingsClone.userData.details.scale,
    settings.userData.details.scale,
    restored.userData.details !== settings.userData.details
  ];
  result["Material.instance.clippingPlanes"] = [
    settingsClone.clippingPlanes![0].normal.toArray(),
    settings.clippingPlanes[0].normal.toArray(),
    settingsClone.clippingPlanes![0].constant
  ];

  const physical = new THREE.MeshPhysicalMaterial();
  const featureNames = [
    "anisotropy",
    "clearcoat",
    "iridescence",
    "dispersion",
    "sheen",
    "transmission"
  ];
  const physicalState: any = physical;
  for (let i = 0; i < featureNames.length; i++) {
    const key = featureNames[i];
    const states = [physical.version];
    physicalState[key] = 0.625;
    states.push(physical.version);
    physicalState[key] = 0.25;
    states.push(physical.version);
    const material: any = physical.clone();
    physicalState[key] = 0;
    result["MeshPhysicalMaterial.prototype." + key] = [
      states,
      physical.version,
      physicalState[key],
      material[key],
      material.version
    ];
  }
  const defaultReflection = physical.reflectivity;
  physical.reflectivity = 0.25;
  const refraction = Math.round(physical.ior * 1000000);
  physical.ior = 5;
  result["MeshPhysicalMaterial.instance.reflectivity"] = [
    defaultReflection,
    refraction,
    physical.reflectivity
  ];
  compareSettings("MeshPhysicalMaterial", physical, {
    ior: 1.45,
    clearcoatRoughness: 0.75,
    thickness: 0.2,
    specularIntensity: 0.6,
    sheenRoughness: 0.5,
    anisotropyRotation: 0.125,
    iridescenceIOR: 1.28
  });
  const unlimited = physical.attenuationDistance === Infinity;
  physical.attenuationDistance = 2.5;
  physical.iridescenceThicknessRange[0] = 125;
  physical.attenuationColor.set(0xff5500);
  physical.specularColor.set(0x332211);
  physical.sheenColor.set(0xff1234);
  physical.clearcoatNormalScale.set(2, 3);
  const brushed = new THREE.MeshPhysicalMaterial();
  result["MeshPhysicalMaterial.prototype.copy"] = [
    brushed.copy(physical) === brushed,
    brushed.ior,
    brushed.specularColor !== physical.specularColor
  ];
  physical.iridescenceThicknessRange[1] = 550;
  physical.clearcoatNormalScale.set(3, 4);
  result["MeshPhysicalMaterial.instance.attenuationDistance"] = [
    unlimited,
    brushed.attenuationDistance
  ];
  result["MeshPhysicalMaterial.instance.iridescenceThicknessRange"] = [
    brushed.iridescenceThicknessRange,
    physical.iridescenceThicknessRange
  ];
  result["MeshPhysicalMaterial.instance.clearcoatNormalScale"] = [
    brushed.clearcoatNormalScale.toArray(),
    physical.clearcoatNormalScale.toArray()
  ];
  result["MeshPhysicalMaterial.instance.specularColor"] =
    brushed.specularColor.getHex();
  result["MeshPhysicalMaterial.instance.attenuationColor"] =
    brushed.attenuationColor.getHex();
  result["MeshPhysicalMaterial.instance.sheenColor"] = brushed.sheenColor.getHex();
  result["MeshPhysicalMaterial.instance.defines"] = (brushed as any).defines;
  maps("MeshPhysicalMaterial", physical, [
    "anisotropyMap",
    "clearcoatMap",
    "clearcoatNormalMap",
    "clearcoatRoughnessMap",
    "iridescenceMap",
    "iridescenceThicknessMap",
    "sheenColorMap",
    "sheenRoughnessMap",
    "specularColorMap",
    "specularIntensityMap",
    "thicknessMap",
    "transmissionMap"
  ]);
  const commonMaps = ["map", "alphaMap", "displacementMap"];
  const normalMaps = ["normalMap", "bumpMap", "displacementMap"];
  const litMaps = [
    "map",
    "alphaMap",
    "aoMap",
    "emissiveMap",
    "lightMap",
    "normalMap",
    "bumpMap",
    "displacementMap"
  ];
  maps("MeshDepthMaterial", depth, commonMaps);
  maps("MeshDistanceMaterial", distance, commonMaps);
  maps("MeshNormalMaterial", norm, normalMaps);
  maps("MeshMatcapMaterial", cap, [
    "map",
    "alphaMap",
    "matcap",
    "normalMap",
    "bumpMap",
    "displacementMap"
  ]);
  maps("MeshPhongMaterial", phong, litMaps.concat(["specularMap", "envMap"]));
  maps("MeshToonMaterial", toon, litMaps.concat(["gradientMap"]));
  maps("LineBasicMaterial", ink, ["map"]);
  maps("PointsMaterial", points, ["map", "alphaMap"]);
  maps("SpriteMaterial", sprite, ["map", "alphaMap"]);
  compareSettings("MeshDepthMaterial", depth, {
    depthPacking: THREE.RGBADepthPacking,
    wireframe: false,
    wireframeLinewidth: 2,
    displacementScale: 1.25,
    displacementBias: -2
  });
  compareSettings("MeshDistanceMaterial", distance, {
    displacementScale: 2,
    displacementBias: 0.25
  });
  compareSettings("MeshNormalMaterial", norm, {
    wireframe: true,
    wireframeLinewidth: 2,
    flatShading: false,
    bumpScale: 2,
    normalMapType: THREE.ObjectSpaceNormalMap,
    displacementScale: 1.5,
    displacementBias: -1
  });
  compareSettings("MeshMatcapMaterial", cap, {
    fog: false,
    flatShading: true,
    bumpScale: 2,
    normalMapType: THREE.ObjectSpaceNormalMap,
    displacementScale: 2,
    displacementBias: 0.125
  });
  compareSettings("MeshPhongMaterial", phong, {
    fog: false,
    flatShading: true,
    shininess: 20,
    wireframe: true,
    wireframeLinewidth: 3,
    wireframeLinecap: "square",
    wireframeLinejoin: "bevel",
    bumpScale: 0.375,
    normalMapType: THREE.ObjectSpaceNormalMap,
    displacementScale: 0.5,
    displacementBias: 0.375,
    emissiveIntensity: 0.75,
    aoMapIntensity: 0.5,
    lightMapIntensity: 0.25,
    combine: THREE.AddOperation,
    reflectivity: 0.5,
    refractionRatio: 0.9
  });
  compareSettings("MeshToonMaterial", toon, {
    fog: false,
    wireframe: true,
    wireframeLinewidth: 2,
    wireframeLinecap: "square",
    wireframeLinejoin: "bevel",
    bumpScale: 0.375,
    normalMapType: THREE.ObjectSpaceNormalMap,
    displacementScale: 1.5,
    displacementBias: -0.5,
    emissiveIntensity: 0.625,
    aoMapIntensity: 0.375,
    lightMapIntensity: 0.125
  });
  compareSettings("LineBasicMaterial", ink, {
    linewidth: 4,
    linecap: "round",
    linejoin: "miter",
    fog: false
  });
  compareSettings("LineDashedMaterial", dash, { scale: 4, dashSize: 3, gapSize: 0.25 });
  compareSettings("PointsMaterial", points, {
    size: 6,
    sizeAttenuation: true,
    fog: false
  });
  compareSettings("SpriteMaterial", sprite, {
    rotation: 0.125,
    sizeAttenuation: false,
    transparent: false,
    fog: false
  });
  compareSettings("ShadowMaterial", shadow, { transparent: false, fog: false });
  const identity = (name: string, material: any) => {
    result[name + ".instance.type"] = [material.type, material.clone().type];
    result[name + ".instance.is" + name] = [
      material["is" + name],
      material.clone()["is" + name]
    ];
  };
  const inspectCopy = (name: string, original: any, destination: any) => {
    identity(name, original);
    original.name = "original";
    original.opacity = 0.375;
    const copied = destination.copy(original);
    original.opacity = 0.875;
    result[name + ".prototype.copy"] = [
      copied === destination,
      copied !== original,
      copied.type,
      copied.opacity,
      original.opacity,
      copied.name
    ];
    if (original.color) {
      original.color.set(0x42df18);
      const colors = [
        original.color.getHex(),
        destination.color.getHex(),
        destination.color !== original.color
      ];
      if (name === "LineDashedMaterial") {
        // The inherited color field belongs to LineBasicMaterial in r180.
        result[name + ".prototype.copy"].push(colors);
      } else {
        result[name + ".instance.color"] = colors;
      }
    }
    if (original.normalScale) {
      original.normalScale.set(-3, 4);
      result[name + ".instance.normalScale"] = [
        original.normalScale.toArray(),
        destination.normalScale.toArray(),
        original.normalScale !== destination.normalScale
      ];
    }
  };
  const meshSettings = (name: string, source: any, destination: any) => {
    const lit = name !== "MeshBasicMaterial";
    const standard = name === "MeshStandardMaterial";
    const settings: any = {
      fog: false,
      wireframe: true,
      wireframeLinewidth: 3,
      wireframeLinecap: "square",
      wireframeLinejoin: "bevel",
      aoMapIntensity: 0.25,
      lightMapIntensity: 0.75
    };
    if (lit) {
      settings.bumpScale = 0.25;
      settings.displacementBias = -0.5;
      settings.displacementScale = 2;
      settings.flatShading = true;
      settings.normalMapType = THREE.ObjectSpaceNormalMap;
      settings.emissiveIntensity = 0.375;
    }
    if (standard) {
      settings.roughness = 0.5;
      settings.metalness = 0.25;
      settings.envMapIntensity = 1.25;
    } else {
      settings.combine = THREE.AddOperation;
      settings.reflectivity = 0.5;
      settings.refractionRatio = 0.875;
    }
    compareSettings(name, source, settings);
    const slots = lit ? litMaps : ["map", "alphaMap", "aoMap", "lightMap"];
    maps(
      name,
      source,
      slots.concat(
        standard
          ? ["envMap", "metalnessMap", "roughnessMap"]
          : ["envMap", "specularMap"]
      )
    );
    const rotation = destination.envMapRotation;
    const initial = source.envMapRotation.toArray();
    source.envMapRotation.set(0.25, 1, -2, "YZX");
    if (lit) {
      source.setValues({ emissive: 0x112244 });
    }
    if (standard) {
      source.defines.CUSTOM = 1;
    }
    inspectCopy(name, source, destination);
    source.envMapRotation.set(3, 2, 1);
    result[name + ".instance.envMapRotation"] = [
      initial,
      source.envMapRotation.toArray(),
      destination.envMapRotation.toArray(),
      destination.envMapRotation === rotation
    ];
    if (lit) {
      source.emissive.set(0x112233);
      result[name + ".instance.emissive"] = [
        source.emissive.getHex(),
        destination.emissive.getHex(),
        source.emissive !== destination.emissive
      ];
    }
    if (standard) {
      result[name + ".instance.defines"] = [
        source.defines,
        destination.defines,
        source.defines !== destination.defines
      ];
    }
  };
  meshSettings(
    "MeshBasicMaterial",
    new THREE.MeshBasicMaterial({ color: "#123abc" }),
    new THREE.MeshBasicMaterial()
  );
  meshSettings(
    "MeshStandardMaterial",
    new THREE.MeshStandardMaterial({ color: "#124578" }),
    new THREE.MeshStandardMaterial()
  );
  meshSettings(
    "MeshLambertMaterial",
    new THREE.MeshLambertMaterial({ color: "#adbcde" }),
    new THREE.MeshLambertMaterial()
  );
  identity("MeshPhysicalMaterial", physical);
  identity("RawShaderMaterial", raw);
  inspectCopy("MeshDepthMaterial", depth, new THREE.MeshDepthMaterial());
  inspectCopy("MeshDistanceMaterial", distance, new THREE.MeshDistanceMaterial());
  inspectCopy("MeshNormalMaterial", norm, new THREE.MeshNormalMaterial());
  inspectCopy("MeshMatcapMaterial", cap, new THREE.MeshMatcapMaterial());
  inspectCopy("MeshPhongMaterial", phong, new THREE.MeshPhongMaterial());
  inspectCopy("MeshToonMaterial", toon, new THREE.MeshToonMaterial());
  inspectCopy("LineBasicMaterial", ink, new THREE.LineBasicMaterial());
  inspectCopy("LineDashedMaterial", dash, new THREE.LineDashedMaterial());
  inspectCopy("PointsMaterial", points, new THREE.PointsMaterial());
  inspectCopy("SpriteMaterial", sprite, new THREE.SpriteMaterial());
  inspectCopy("ShadowMaterial", shadow, new THREE.ShadowMaterial());
  result["MeshPhongMaterial.instance.specular"] = [
    gloss.specular.getHex(),
    phong.specular.getHex()
  ];
  phong.emissive.set(0x102030);
  result["MeshPhongMaterial.instance.emissive"] = [
    gloss.emissive.getHex(),
    phong.clone().emissive.getHex()
  ];
  result["MeshToonMaterial.instance.emissive"] = [
    toon.emissive.getHex(),
    toon.clone().emissive.getHex()
  ];
  result["MeshToonMaterial.instance.defines"] = (toon as any).defines;
  result["MeshMatcapMaterial.instance.defines"] = (cap as any).defines;

  identity("ShaderMaterial", shader);
  compareSettings("ShaderMaterial", shader, {
    lights: true,
    fog: true,
    clipping: true,
    wireframe: true,
    wireframeLinewidth: 4,
    forceSinglePass: false,
    uniformsNeedUpdate: true,
    linewidth: 2,
    glslVersion: THREE.GLSL3
  });
  const program: any = shader;
  const unsetIndex = program.index0AttributeName === undefined;
  program.index0AttributeName = "uv";
  program.setValues({ index0AttributeName: "position" });
  result["ShaderMaterial.instance.index0AttributeName"] = [
    unsetIndex,
    program.index0AttributeName,
    program.clone().index0AttributeName === undefined
  ];
  program.defines = { LAYERS: 2 };
  program.extensions.multiDraw = true;
  program.uniformsGroups.push(group);
  const configured: any = new THREE.ShaderMaterial();
  result["ShaderMaterial.prototype.copy"] = [
    configured.copy(program) === configured,
    configured.uuid !== program.uuid,
    configured.uniforms.ink.value !== program.uniforms.ink.value
  ];
  program.defines.LAYERS = 4;
  program.extensions.multiDraw = false;
  result["ShaderMaterial.instance.defines"] = [
    configured.defines.LAYERS,
    program.defines.LAYERS
  ];
  result["ShaderMaterial.instance.extensions"] = [
    configured.extensions.multiDraw,
    program.extensions.multiDraw,
    configured.extensions.clipCullDistance
  ];
  result["ShaderMaterial.instance.defaultAttributeValues"] = [
    configured.defaultAttributeValues.color,
    configured.defaultAttributeValues.uv,
    configured.defaultAttributeValues.uv1
  ];
  result["ShaderMaterial.instance.uniformsGroups"] = [
    configured.uniformsGroups.length,
    configured.uniformsGroups[0] !== group,
    configured.uniformsGroups[0].name
  ];
  result["ShaderMaterial.instance.uniforms"] = [
    shaderCopy.uniforms.ink.value.getHex(),
    shader.uniforms.ink.value.getHex()
  ];
  result["ShaderMaterial.instance.vertexShader"] = configured.vertexShader;
  result["ShaderMaterial.instance.fragmentShader"] = configured.fragmentShader;
  const fogState: any = fog;
  const mist: any = exp;
  fogState.name = "bay";
  mist.name = "sea";
  result["Fog.prototype.clone"] = [
    copy.color !== fog.color,
    copy.color.getHex(),
    fog.color.getHex()
  ];
  result["Fog.instance.name"] = [fogState.name, fogState.clone().name];
  result["Fog.instance.near"] = [fog.near, copy.near];
  result["Fog.instance.far"] = [fog.far, copy.far];
  result["Fog.instance.color"] = [copy.color.getHex(), fog.color.getHex()];
  result["Fog.instance.isFog"] = fogState.isFog;
  result["Fog.prototype.toJSON"] = fogState.toJSON();
  result["FogExp2.instance.name"] = [mist.name, mist.clone().name];
  result["FogExp2.instance.density"] = [mist.density, expCopy.density];
  result["FogExp2.instance.color"] = mist.color.getHex();
  result["FogExp2.instance.isFogExp2"] = mist.isFogExp2;
  result["FogExp2.prototype.clone"] = [
    mist.color !== expCopy.color,
    expCopy.color.getHex(),
    mist.color.getHex()
  ];
  result["FogExp2.prototype.toJSON"] = mist.toJSON();
  result["Uniform.prototype.clone"] = [
    backup.value !== uniform.value,
    backup.value.toArray()
  ];
  result["Uniform.instance.value"] = [uniform.value.toArray(), backup.value.toArray()];
  const block: any = new THREE.UniformsGroup();
  result["UniformsGroup.prototype.setName"] = [
    block.setName("CameraBlock") === block,
    block.name
  ];
  result["UniformsGroup.prototype.setUsage"] = [
    block.usage,
    block.setUsage(THREE.StreamDrawUsage) === block,
    block.usage
  ];
  result["UniformsGroup.prototype.add"] = [
    block.add(uniform) === block,
    block.add(backup) === block,
    block.uniforms.length
  ];
  result["UniformsGroup.instance.uniforms"] = [
    block.uniforms[0] === uniform,
    block.uniforms[1] === backup
  ];
  result["UniformsGroup.instance.name"] = [block.name, groupCopy.name];
  result["UniformsGroup.instance.usage"] = [block.usage, groupCopy.usage];
  result["UniformsGroup.instance.isUniformsGroup"] = block.isUniformsGroup;
  const destination: any = new THREE.UniformsGroup();
  result["UniformsGroup.instance.id"] = [
    Number.isInteger(block.id),
    block.id < destination.id
  ];
  result["UniformsGroup.prototype.copy"] = [
    destination.copy(block) === destination,
    destination.uniforms[1] !== backup,
    destination.uniforms[1].value !== backup.value,
    destination.name
  ];
  result["UniformsGroup.prototype.clone"] = [
    groupCopy.uniforms[0].value !== uniform.value,
    groupCopy.uniforms[0].value.z,
    uniform.value.z
  ];
  result["UniformsGroup.prototype.remove"] = [
    block.remove(uniform) === block,
    block.uniforms.length,
    block.uniforms[0] === backup
  ];
  let freed = 0;
  block.addEventListener("dispose", () => {
    freed++;
  });
  block.dispose();
  result["UniformsGroup.prototype.dispose"] = freed;
  const clonedUniforms = THREE.UniformsUtils.clone(source);
  result["UniformsUtils.clone"] = [
    clonedUniforms.weights.value !== source.weights.value,
    clonedUniforms.tint.value !== source.tint.value,
    clonedUniforms.tint.value.getHex()
  ];
  result["UniformsUtils.merge"] = [
    combined.speed.value,
    source.speed.value,
    combined.weights.value,
    source.weights.value
  ];
  const rgb = new THREE.Color();
  result["Color.prototype.set"] = [rgb.set("#363") === rgb, rgb.getHex()];
  result["Color.prototype.setHex"] = [rgb.setHex(0x58aabb) === rgb, rgb.getHexString()];
  result["Color.prototype.setRGB"] = [
    rgb.setRGB(0.25, 0.5, 0.75) === rgb,
    rgb.toArray()
  ];
  const rgbCopy = rgb.clone();
  result["Color.prototype.clone"] = [rgbCopy !== rgb, rgbCopy.toArray()];
  result["Color.prototype.setScalar"] = [rgb.setScalar(0.25) === rgb, rgb.toArray()];
  result["Color.prototype.equals"] = [rgb.equals(rgbCopy), rgb.equals(rgb)];
  result["Color.instance.isColor"] = rgb.isColor;
  result["Color.instance.r"] = [rgb.r, rgbCopy.r];
  result["Color.instance.g"] = [rgb.g, rgbCopy.g];
  result["Color.instance.b"] = [rgb.b, rgbCopy.b];
  result["Color.prototype.add"] = rgb.clone().add(rgbCopy).toArray();
  result["Color.prototype.sub"] = rgb.clone().sub(rgbCopy).toArray();
  result["Color.prototype.multiply"] = rgb.clone().multiply(rgbCopy).toArray();
  result["Color.prototype.multiplyScalar"] = rgb.clone().multiplyScalar(1.5).toArray();
  result["Color.prototype.lerp"] = rgb.clone().lerp(rgbCopy, 0.25).toArray();
  result["Color.prototype.getHexString"] = [
    rgb.getHexString(),
    rgb.getHexString(THREE.LinearSRGBColorSpace)
  ];
  result["Color.prototype.getHex"] = [
    rgb.getHex(),
    rgb.getHex(THREE.LinearSRGBColorSpace)
  ];
  result["Color.prototype.copy"] = [rgb.copy(rgbCopy) === rgb, rgb.toArray()];
  const array = [8, 0, 0, 0, 7];
  result["Color.prototype.toArray"] = [rgb.toArray(array, 1) === array, array];
  result["Color.prototype.fromArray"] = [
    rgb.fromArray([4, 0.125, 0.5, 0.25], 1) === rgb,
    rgb.toArray()
  ];
  const toLinear = rgb.clone().convertSRGBToLinear();
  result["Color.prototype.convertSRGBToLinear"] = [
    Math.round(toLinear.r * 1e6),
    Math.round(toLinear.b * 1e6)
  ];
  result["Color.prototype.convertLinearToSRGB"] = Math.round(
    toLinear.convertLinearToSRGB().g * 1e6
  );
  const sampleColor = new THREE.Color(0.25, 0.125, 0.75);
  const cyan = new THREE.Color(0, 1, 1);
  function channels(value: { r: number; g: number; b: number }) {
    return [value.r, value.g, value.b].map(
      (channel: number) => Math.round(channel * 1e9) + 0
    );
  }
  const swatch = sampleColor.clone();
  result["Color.prototype.addScalar"] = [
    swatch.addScalar(-0.5) === swatch,
    swatch.toArray()
  ];
  result["Color.prototype.addColors"] = swatch.addColors(cyan, sampleColor).toArray();
  result["Color.prototype.lerpColors"] = swatch
    .lerpColors(sampleColor, swatch, 0.25)
    .toArray();
  result["Color.prototype.copyLinearToSRGB"] = [
    channels(swatch.copyLinearToSRGB(sampleColor)),
    sampleColor.toArray()
  ];
  result["Color.prototype.copySRGBToLinear"] = [
    channels(swatch.copySRGBToLinear(sampleColor)),
    sampleColor.toArray()
  ];
  result["Color.prototype.setFromVector3"] = swatch
    .setFromVector3(new THREE.Vector3(0.5, 0.25, 0.125))
    .toArray();
  result["Color.prototype.applyMatrix3"] = swatch
    .applyMatrix3(new THREE.Matrix3().set(1, 0, 2, 3, 0, 1, 2, 4, 0))
    .toArray();
  result["Color.prototype.fromBufferAttribute"] = swatch
    .fromBufferAttribute(
      new THREE.Float32BufferAttribute([1, 1, 1, 0, 0.25, 0.5, 0.75, 1], 4),
      1
    )
    .toArray();
  const rgbOut = { r: 0, g: 0, b: 0 };
  result["Color.prototype.getRGB"] = [
    swatch.getRGB(rgbOut) === rgbOut,
    rgbOut.r,
    rgbOut.g,
    rgbOut.b,
    channels(swatch.getRGB(new THREE.Color(), THREE.SRGBColorSpace))
  ];
  const hslOut = { h: 0, s: 0, l: 0 };
  result["Color.prototype.getHSL"] = [
    cyan.getHSL(hslOut) === hslOut,
    hslOut.h,
    hslOut.s,
    hslOut.l,
    new THREE.Color().setScalar(0.25).getHSL(hslOut)
  ];
  result["Color.prototype.setHSL"] = [
    channels(swatch.setHSL(-0.25, 1.25, 0.5)),
    channels(swatch.setHSL(1.25, 0.5, 0.25, THREE.SRGBColorSpace)),
    swatch.setHSL(0.1, 0, -1).toArray()
  ];
  result["Color.prototype.offsetHSL"] = channels(
    cyan.clone().offsetHSL(0.25, -0.25, 0.125)
  );
  result["Color.prototype.lerpHSL"] = channels(cyan.clone().lerpHSL(sampleColor, 0.6));
  result["Color.prototype.setColorName"] = [
    swatch.setColorName("BlanchedAlmond").getHexString(),
    swatch
      .setColorName("teal", THREE.LinearSRGBColorSpace)
      .getHex(THREE.LinearSRGBColorSpace)
  ];
  result["Color.NAMES"] = [
    Object.keys(THREE.Color.NAMES).length,
    THREE.Color.NAMES.aliceblue,
    THREE.Color.NAMES.rebeccapurple,
    THREE.Color.NAMES.yellowgreen
  ];
  const styles = [
    "#fa6",
    "#08b4d2",
    "royalblue",
    "rgb( 312, 64,0 )",
    "rgba(0%,50%,100%,1)",
    "hsl( 240, 60%, 62.5% )",
    "hsla(20.5, 42%, 30%,1)",
    "rgb(1,2%,3)",
    "hsl(20,30,40)"
  ];
  result["Color.prototype.setStyle"] = styles.map((text) =>
    swatch.setStyle(text).getHexString()
  );
  result["Color.prototype.getStyle"] = [
    sampleColor.getStyle(),
    sampleColor.getStyle(THREE.LinearSRGBColorSpace),
    new THREE.Color("rgb(48, 96, 144)").getStyle()
  ];
  result["Color.prototype.toJSON"] = [
    sampleColor.toJSON(),
    new THREE.Color("#5ab").toJSON()
  ];
  const manager: any = THREE.ColorManagement;
  const primary = manager.spaces[THREE.SRGBColorSpace];
  result["ColorManagement.spaces"] = [
    Object.keys(manager.spaces).sort(),
    primary.whitePoint,
    primary.luminanceCoefficients,
    primary.toXYZ.toArray(),
    primary.fromXYZ.toArray()
  ];
  result["ColorManagement.getTransfer"] = [
    manager.getTransfer(THREE.SRGBColorSpace),
    manager.getTransfer(THREE.LinearSRGBColorSpace),
    manager.getTransfer(THREE.NoColorSpace)
  ];
  result["ColorManagement.getPrimaries"] = [
    manager.getPrimaries(THREE.SRGBColorSpace) ===
      manager.getPrimaries(THREE.LinearSRGBColorSpace),
    manager.getPrimaries(THREE.SRGBColorSpace)
  ];
  const luminosity = new THREE.Vector3();
  result["ColorManagement.getLuminanceCoefficients"] = [
    manager.getLuminanceCoefficients(luminosity) === luminosity,
    luminosity.toArray()
  ];
  const custom = {
    primaries: [0.64, 0.33, 0.3, 0.6, 0.15, 0.06],
    whitePoint: [0.3127, 0.329],
    transfer: THREE.LinearTransfer,
    luminanceCoefficients: [0.25, 0.5, 0.25],
    toXYZ: new THREE.Matrix3().makeScale(2, 4),
    fromXYZ: new THREE.Matrix3().makeScale(0.5, 0.25),
    outputColorSpaceConfig: {
      drawingBufferColorSpace: THREE.SRGBColorSpace,
      toneMappingMode: "extended"
    }
  };
  manager.define({ scaled: custom });
  result["ColorManagement.define"] = [
    manager.spaces.scaled === custom,
    manager.getLuminanceCoefficients(luminosity, "scaled").toArray(),
    channels(
      manager.convert(sampleColor.clone(), "scaled", THREE.LinearSRGBColorSpace)
    ),
    channels(manager.convert(sampleColor.clone(), THREE.SRGBColorSpace, "scaled"))
  ];
  result["ColorManagement.getToneMappingMode"] = [
    manager.getToneMappingMode(THREE.SRGBColorSpace),
    manager.getToneMappingMode("scaled")
  ];
  delete manager.spaces.scaled;
  result["ColorManagement.toWorkingColorSpace"] = channels(
    manager.toWorkingColorSpace(sampleColor.clone(), THREE.SRGBColorSpace)
  );
  result["ColorManagement.fromWorkingColorSpace"] = channels(
    manager.fromWorkingColorSpace(sampleColor.clone(), THREE.SRGBColorSpace)
  );
  result["ColorManagement.enabled"] = THREE.ColorManagement.enabled;
  result["ColorManagement.workingColorSpace"] = THREE.ColorManagement.workingColorSpace;
  result["ColorManagement.colorSpaceToWorking"] = [
    linear === display,
    Math.round(linear.g * 1e6)
  ];
  result["ColorManagement.workingToColorSpace"] = Math.round(converted.b * 1e6);
  result["ColorManagement.convert"] = Math.round(
    THREE.ColorManagement.convert(
      rgb.clone(),
      THREE.SRGBColorSpace,
      THREE.LinearSRGBColorSpace
    ).g * 1e6
  );
  const finish: any = new THREE.MeshPhongMaterial();
  finish.envMapRotation.set(0.25, 1, 2, "XYZ");
  const savedFinish = finish.clone();
  finish.envMapRotation.set(0, 0, 0);
  result["MeshPhongMaterial.instance.envMapRotation"] = [
    finish.envMapRotation !== savedFinish.envMapRotation,
    savedFinish.envMapRotation.toArray()
  ];
  const serialMat: any = new THREE.Material();
  serialMat.uuid = "base";
  serialMat.name = "overlay";
  serialMat.userData = { label: "draft" };
  serialMat.blendColor.set(0x882211);
  serialMat.transparent = true;
  serialMat.depthWrite = false;
  serialMat.opacity = 0.5;
  serialMat.side = 2;
  serialMat.alphaTest = 0.25;
  const testProgram = { uniforms: { gain: { value: 3 } } };
  result["Material.prototype.onBeforeCompile"] = [
    serialMat.onBeforeCompile(testProgram, {}) === undefined,
    testProgram
  ];
  const keyed: any = new THREE.Material();
  const baseKey = keyed.customProgramCacheKey();
  let runs = 0;
  const compileHook: any = () => {
    runs++;
  };
  compileHook.toString = () => "shader:diffuse";
  keyed.onBeforeCompile = compileHook;
  const diffuseKey = keyed.customProgramCacheKey();
  compileHook.toString = () => "shader:normal";
  result["Material.prototype.customProgramCacheKey"] = [
    typeof baseKey,
    baseKey === serialMat.onBeforeCompile.toString(),
    diffuseKey,
    keyed.customProgramCacheKey(),
    runs
  ];
  result["Material.prototype.onBeforeRender"] = [
    serialMat.onBeforeRender({}, null, null, null, null, null) === undefined,
    serialMat.version,
    serialMat.depthWrite
  ];
  result["Material.prototype.toJSON"] = JSON.parse(JSON.stringify(serialMat.toJSON()));
  const serialShader: any = new THREE.ShaderMaterial({
    vertexShader: "void main(){gl_Position=vec4(0.0);}",
    fragmentShader: "void main(){gl_FragColor=vec4(1.0);}",
    defines: { LAYERS: 3 },
    uniforms: {
      gain: { value: 2 },
      tint: { value: new THREE.Color(0x996633) },
      point: { value: new THREE.Vector3(4, 5, 6) },
      transform: { value: new THREE.Matrix4().makeTranslation(1, 2, 3) }
    }
  });
  serialShader.uuid = "testProgram";
  serialShader.extensions.multiDraw = true;
  result["ShaderMaterial.prototype.toJSON"] = JSON.parse(
    JSON.stringify(serialShader.toJSON())
  );
  return result;
}
