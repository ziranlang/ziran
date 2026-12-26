import * as THREE from "three";

// These exports are strings. Compare every character, including whitespace,
// in the installed r180 sources with the public C-backed module exports.
export function shaderSources() {
  const result: any = {};
  const chunks: any = THREE.ShaderChunk;
  const names = Object.keys(chunks);
  for (let i = 0; i < names.length; i++) {
    const name = names[i];
    result["ShaderChunk." + name] = chunks[name];
  }
  return result;
}
