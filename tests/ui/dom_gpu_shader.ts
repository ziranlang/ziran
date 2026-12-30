import { print } from "ziran";

export async function main() {
  const gpu = (window.navigator as any).gpu;
  const adapter = await gpu.requestAdapter({ forceFallbackAdapter: true });
  const device = await adapter.requestDevice();
  for (const code of [
    "override n:u32=1u; @compute @workgroup_size(n) fn main() {}",
    "override width:u32; @compute @workgroup_size(width,2u,1) fn run(@builtin(global_invocation_id) id:vec3<u32>) {}",
    "@vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(1,0,0,1);}",
    `/* nested /* comment */ */ override alpha:f32=.5f;
     @fragment fn tint(@builtin(position) p:vec4<f32>)->@location(0) vec4f {
       return vec4<f32>(p.yx, -1e-1, alpha);
     }`
  ]) {
    const shader = device.createShaderModule({ label: "CPU", code });
    const info = await shader.getCompilationInfo();
    if (
      shader.label !== "CPU" ||
      !(info instanceof (window as any).GPUCompilationInfo) ||
      info.messages.length !== 0
    ) {
      throw Error("Valid shader rejected " + code);
    }
  }
  for (const code of [
    "// 🌿\r\n  unsupported",
    "@compute @workgroup_size(0) fn main() {}",
    "@compute @workgroup_size(missing) fn main() {}",
    "@compute @workgroup_size(1) fn main() { loop {} }",
    "@vertex fn v()->@builtin(position) vec4f{return vec4f(1,2);}",
    "@fragment fn f()->@location(0) vec4f{return missing;}",
    "@fragment fn f(@location(0) x:vec2f)->@location(0) vec4f{return vec4f(x.z);}",
    "@compute @workgroup_size(1) fn main() {} /*"
  ]) {
    device.pushErrorScope("validation");
    const shader = device.createShaderModule({ code });
    const info = await shader.getCompilationInfo();
    const message = info.messages[0];
    if (
      !(message instanceof (window as any).GPUCompilationMessage) ||
      message.type !== "error" ||
      !message.message ||
      message.lineNum < 1 ||
      message.linePos < 1 ||
      message.offset + message.length > code.length ||
      !(await device.popErrorScope())
    ) {
      throw Error("Missing shader diagnostic " + code);
    }
    if (
      code.includes("unsupported") &&
      (message.offset !== code.indexOf("unsupported") ||
        message.lineNum !== 2 ||
        message.linePos !== 3 ||
        message.length !== 11)
    ) {
      throw Error("Wrong UTF-16 diagnostic span");
    }
  }
  device.destroy();
  print("CPU WebGPU shader modules passed");
}
