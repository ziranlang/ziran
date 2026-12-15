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
  return result;
}
