import { print } from "ziran";

export async function main() {
  const adapter = await (window.navigator as any).gpu.requestAdapter();
  const device = await adapter.requestDevice();
  device.pushErrorScope("validation");
  const module = device.createShaderModule({
    code: `
 override width: u32 = 1u;
 @group(0) @binding(3) var<storage, read_write> data: array<u32>;
 @compute @workgroup_size(width, 2, 1)
 fn update(@builtin(global_invocation_id) gid: vec3<u32>,
           @builtin(local_invocation_index) lane: u32,
           @builtin(num_workgroups) grid: vec3u) {
   let i = gid.x + gid.y * grid.x * width;
   data[i] = data[i] * 3u + lane + 1u;
 }`
  });
  const info = await module.getCompilationInfo();
  if (info.messages.length) {
    throw Error(info.messages[0].message);
  }
  const pipeline = await device.createComputePipelineAsync({
    label: "transform",
    layout: "auto",
    compute: { module, entryPoint: "update", constants: { width: 2 } }
  });
  const layout = pipeline.getBindGroupLayout(0);
  const a = device.createBuffer({ size: 32, usage: 140 });
  const b = device.createBuffer({ size: 32, usage: 140 });
  const counts = device.createBuffer({ size: 16, usage: 264 });
  const output = device.createBuffer({ size: 64, usage: 9 });
  const first = device.createBindGroup({
    layout,
    entries: [{ binding: 3, resource: { buffer: a } }]
  });
  const second = device.createBindGroup({
    layout,
    entries: [{ binding: 3, resource: { buffer: b } }]
  });
  const encoder = device.createCommandEncoder();
  const pass = encoder.beginComputePass();
  pass.setPipeline(pipeline);
  pass.setBindGroup(0, first);
  pass.dispatchWorkgroups(2);
  pass.setBindGroup(0, second);
  pass.dispatchWorkgroupsIndirect(counts, 4);
  pass.dispatchWorkgroups(0);
  pass.end();
  encoder.copyBufferToBuffer(a, 0, output, 0, 32);
  encoder.copyBufferToBuffer(b, 0, output, 32, 32);
  const command = encoder.finish();
  // Both inputs change after recording. The indirect grid reaches half of b.
  device.queue.writeBuffer(a, 0, new Uint32Array([1, 2, 3, 4, 5, 6, 7, 8]));
  device.queue.writeBuffer(counts, 4, new Uint32Array([1, 1, 1]));
  device.queue.submit([command]);
  await output.mapAsync(1);
  const result = new Uint32Array(output.getMappedRange());
  const expected = [4, 8, 10, 14, 18, 22, 24, 28, 1, 2, 3, 4, 0, 0, 0, 0];
  for (let i = 0; i < expected.length; i++) {
    if (result[i] !== expected[i]) {
      throw Error("Dispatch mismatch at " + i + " got " + result[i]);
    }
  }
  output.unmap();
  const error = await device.popErrorScope();
  if (error) {
    throw Error(error.message);
  }
  device.pushErrorScope("validation");
  device.createComputePipeline({
    layout: "auto",
    compute: { module, constants: { width: 129 } }
  });
  if (!(await device.popErrorScope())) {
    throw Error("Accepted more than 256 invocations");
  }
  device.pushErrorScope("validation");
  const bad = device.createCommandEncoder();
  const invalid = bad.beginComputePass();
  invalid.setPipeline(pipeline);
  invalid.setBindGroup(0, first);
  invalid.dispatchWorkgroups(1, 65536);
  invalid.end();
  bad.finish();
  if (!(await device.popErrorScope())) {
    throw Error("Accepted oversized grid");
  }
  device.destroy();
  print("CPU WebGPU deferred compute passed");
}
