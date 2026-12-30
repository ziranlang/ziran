import type { secureBrowser } from "./secure-browser.ts";

// Keep the cross-realm receiver probes. These additional cases need a real
// device and compare bytes produced by the queue, including untouched ranges.
export function gpuReadback({ run }: ReturnType<typeof secureBrowser>) {
  function check(method: string, body: string) {
    const program = run(
      method.includes(".") ? method : "GPUCommandEncoder." + method,
      `const adapter=await window.navigator.gpu.requestAdapter();
      if(!adapter)throw Error('No WebGPU adapter');
      const device=await adapter.requestDevice();
      try{
        device.pushErrorScope('validation');
        const output=device.createBuffer({size:16,usage:9});
        const encoder=device.createCommandEncoder();
        ${body}
        device.queue.submit([encoder.finish()]);
        await output.mapAsync(1);
        const bytes=new Uint8Array(output.getMappedRange());
        print(bytes.join(','));
        output.unmap();
        const error=await device.popErrorScope();
        if(error)throw Error(error.message);
      }finally{device.destroy();}`
    );
    program.id += "-readback";
    Object.assign(program, { hardwareGPU: true });
  }
  check(
    "copyBufferToBuffer",
    `const input=device.createBuffer({size:12,usage:12});
    const data=new Uint8Array([0,0,0,0,1,2,3,4,5,6,7,8]);
    encoder.copyBufferToBuffer(input,4,output,4,8);
    device.queue.writeBuffer(input,0,data);
    data[4]=99;`
  );
  check(
    "copyTextureToBuffer",
    `const texture=device.createTexture({size:[3,2],format:'rgba8unorm',usage:3});
    const src={texture,origin:[1,1]};
    device.queue.writeTexture(src,new Uint8Array([9,8,7,6,5,4,3,2]),{},[2,1]);
    encoder.copyTextureToBuffer(src,{buffer:output,offset:8},[2,1]);`
  );
  check(
    "beginRenderPass",
    `const texture=device.createTexture({size:[2,1],format:'rgba8unorm',usage:17});
    const view=texture.createView();
    encoder.copyTextureToBuffer({texture},{buffer:output},[2,1]);
    const color={r:1,g:0,b:1,a:1};
    const pass=encoder.beginRenderPass({colorAttachments:[{view,clearValue:color,loadOp:'clear',storeOp:'store'}]});
    color.r=0;
    pass.end();
    encoder.beginRenderPass({colorAttachments:[{view,loadOp:'load',storeOp:'store'}]}).end();
    encoder.copyTextureToBuffer({texture},{buffer:output,offset:8},[2,1]);`
  );
  check(
    "GPUComputePassEncoder.dispatchWorkgroups",
    `const module=device.createShaderModule({code:'@group(0) @binding(0) var<storage, read_write> data: array<u32>; @compute @workgroup_size(2) fn transform(@builtin(global_invocation_id) gid: vec3u) { data[gid.x] = data[gid.x] * 2u + gid.x; }'});
    const pipeline=await device.createComputePipelineAsync({layout:'auto',compute:{module,entryPoint:'transform'}});
    const buffer=device.createBuffer({size:16,usage:140});
    const group=device.createBindGroup({layout:pipeline.getBindGroupLayout(0),entries:[{binding:0,resource:{buffer}}]});
    const pass=encoder.beginComputePass();
    pass.setPipeline(pipeline);pass.setBindGroup(0,group);pass.dispatchWorkgroups(2);pass.end();
    encoder.copyBufferToBuffer(buffer,0,output,0,16);
    device.queue.writeBuffer(buffer,0,new Uint32Array([23,42,100,500]));`
  );
  check(
    "GPURenderCommandsMixin.draw",
    `const module=device.createShaderModule({code:'@vertex fn vs(@location(0) xy:vec2f)->@builtin(position) vec4f{return vec4f(xy,0,1);} @fragment fn fs()->@location(0) vec4f{return vec4f(0,1,0,1);}'});
    const pipeline=device.createRenderPipeline({layout:'auto',vertex:{module,entryPoint:'vs',buffers:[{arrayStride:8,attributes:[{shaderLocation:0,offset:0,format:'float32x2'}]}]},fragment:{module,entryPoint:'fs',targets:[{format:'rgba8unorm'}]}});
    const vertex=device.createBuffer({size:24,usage:40});
    const texture=device.createTexture({size:[4,1],format:'rgba8unorm',usage:17});
    const pass=encoder.beginRenderPass({colorAttachments:[{view:texture.createView(),loadOp:'clear',storeOp:'store'}]});
    pass.setPipeline(pipeline);pass.setVertexBuffer(0,vertex);pass.setScissorRect(1,0,2,1);pass.draw(3);pass.end();
    encoder.copyTextureToBuffer({texture},{buffer:output},[4,1]);
    device.queue.writeBuffer(vertex,0,new Float32Array([-1,-1,3,-1,-1,3]));`
  );
}
