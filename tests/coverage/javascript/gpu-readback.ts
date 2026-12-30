import type { secureBrowser } from "./secure-browser.ts";

// Keep the cross-realm receiver probes. These additional cases need a real
// device and compare bytes produced by the queue, including untouched ranges.
export function gpuReadback({ run }: ReturnType<typeof secureBrowser>) {
  function check(method: string, body: string) {
    const program = run(
      "GPUCommandEncoder." + method,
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
}
