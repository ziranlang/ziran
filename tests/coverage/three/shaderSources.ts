import * as THREE from "three";

// These exports are strings. Compare every character, including whitespace,
// in the installed r180 sources with the public C-backed module exports.
export function shaderSources() {
  const result: any = {};
  const sampling = THREE.InterpolationSamplingMode;
  result["InterpolationSamplingMode.NORMAL"] = sampling.NORMAL;
  result["InterpolationSamplingMode.CENTROID"] = sampling.CENTROID;
  result["InterpolationSamplingMode.SAMPLE"] = sampling.SAMPLE;
  result["InterpolationSamplingMode.FIRST"] = sampling.FIRST;
  result["InterpolationSamplingMode.EITHER"] = sampling.EITHER;
  const interpolation = THREE.InterpolationSamplingType;
  result["InterpolationSamplingType.PERSPECTIVE"] = interpolation.PERSPECTIVE;
  result["InterpolationSamplingType.LINEAR"] = interpolation.LINEAR;
  result["InterpolationSamplingType.FLAT"] = interpolation.FLAT;
  result["TimestampQuery.COMPUTE"] = THREE.TimestampQuery.COMPUTE;
  result["TimestampQuery.RENDER"] = THREE.TimestampQuery.RENDER;
  const chunks: any = THREE.ShaderChunk;
  const names = Object.keys(chunks);
  for (let i = 0; i < names.length; i++) {
    const name = names[i];
    result["ShaderChunk." + name] = chunks[name];
  }
  // Compare complete defaults, including the type of mutable uniforms and
  // the properties of structured light arrays. Clone before mutating so
  // repeated evaluations start from an unchanged library.
  function inspect(group: any) {
    const entries: any = {};
    const cloned = THREE.UniformsUtils.clone(group);
    for (const key of Object.keys(group)) {
      const slot = group[key];
      const value = slot.value;
      const copy = cloned[key].value;
      let data = value;
      if (value && value.isColor) {
        copy.setHex(0x123456);
        data = ["Color", value.getHex(), copy.getHex(), copy !== value];
      } else if (value && value.isMatrix3) {
        copy.elements[0] = 9;
        data = ["Matrix3", value.elements, copy.elements, copy !== value];
      } else if (value && (value.isVector2 || value.isVector3)) {
        copy.x = 4;
        data = [
          value.isVector2 ? "Vector2" : "Vector3",
          value.toArray(),
          copy.toArray(),
          copy !== value
        ];
      } else if (Array.isArray(value)) {
        copy.push(1);
        data = [value, copy, copy !== value];
      }
      entries[key] = [data, cloned[key] !== slot, slot.properties || null];
    }
    return entries;
  }
  const groups: any = THREE.UniformsLib;
  for (const name of Object.keys(groups)) {
    result["UniformsLib." + name] = inspect(groups[name]);
  }
  // Resolve each complete source against the chunks compared above.
  function chunkNames(source: string) {
    const matches: string[] = [];
    for (const name of names) {
      if (chunks[name] === source) {
        matches.push(name);
      }
    }
    return matches.sort();
  }
  const shaders: any = THREE.ShaderLib;
  for (const name of Object.keys(shaders)) {
    const program = shaders[name];
    const slots = program.uniforms;
    result["ShaderLib." + name] = [
      chunkNames(program.vertexShader),
      chunkNames(program.fragmentShader),
      inspect(slots),
      slots.diffuse ? slots.diffuse.value !== groups.common.diffuse.value : null,
      slots.normalScale
        ? slots.normalScale.value !== groups.normalmap.normalScale.value
        : null,
      slots.pointLights
        ? slots.pointLights.value !== groups.lights.pointLights.value
        : null,
      slots.mapTransform
        ? slots.mapTransform.value !== shaders.standard.uniforms.mapTransform.value
        : null
    ];
  }
  return result;
}
