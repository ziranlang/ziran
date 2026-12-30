import type { secureBrowser } from "./secure-browser.ts";

// Observe both successful construction and validation through the device's
// error scopes. None of these checks require a shader or a hardware adapter.
export function gpuBindings({ run }: ReturnType<typeof secureBrowser>) {
  function probe(method: string, body: string) {
    const program = run(
      "GPUDevice." + method,
      `const adapter=await window.navigator.gpu.requestAdapter();
      if(!adapter)throw Error('No WebGPU adapter');
      const device=await adapter.requestDevice();
      async function check(invalid:boolean){
        const error=await device.popErrorScope();
        if(invalid ? !(error instanceof window.GPUValidationError) : error!==null)throw Error('Unexpected binding validation');
        print(invalid,error===null);
      }
      try{device.pushErrorScope('validation');${body}}finally{device.destroy();}`
    );
    Object.assign(program, { hardwareGPU: true });
  }
  probe(
    "createBindGroupLayout",
    `const entry={binding:3,visibility:4,buffer:{}};
    const layout=device.createBindGroupLayout({label:'sparse',entries:[entry]});
    print(layout.label,layout instanceof window.GPUBindGroupLayout);await check(false);
    device.pushErrorScope('validation');device.createBindGroupLayout({entries:[entry,entry]});await check(true);
    device.pushErrorScope('validation');device.createBindGroupLayout({entries:[{...entry,sampler:{}}]});await check(true);`
  );
  probe(
    "createBindGroup",
    `const spec={minBindingSize:16};
    const layout=device.createBindGroupLayout({entries:[{binding:3,visibility:4,buffer:spec},{binding:1,visibility:4,sampler:{type:'comparison'}}]});
    spec.minBindingSize=512;
    const buffer=device.createBuffer({size:512,usage:64});
    const sampler=device.createSampler({compare:'less'});
    function group(offset:number,size:number,resource:GPUSampler){return device.createBindGroup({label:'mixed',layout,entries:[{binding:1,resource},{binding:3,resource:{buffer,offset,size}}]});}
    const valid=group(256,16,sampler);print(valid.label,valid instanceof window.GPUBindGroup);await check(false);
    device.pushErrorScope('validation');group(4,16,sampler);await check(true);
    device.pushErrorScope('validation');group(256,8,sampler);await check(true);
    device.pushErrorScope('validation');group(256,260,sampler);await check(true);
    device.pushErrorScope('validation');group(256,16,device.createSampler());await check(true);`
  );
  probe(
    "createPipelineLayout",
    `const entries=Array.from({length:Math.floor(device.limits.maxDynamicUniformBuffersPerPipelineLayout/2)+1},(_,binding)=>({binding,visibility:4,buffer:{hasDynamicOffset:true}}));
    const layout=device.createBindGroupLayout({entries});
    const pipeline=device.createPipelineLayout({label:'dynamic',bindGroupLayouts:[layout]});
    print(pipeline.label,pipeline instanceof window.GPUPipelineLayout);await check(false);
    device.pushErrorScope('validation');device.createPipelineLayout({bindGroupLayouts:[layout,layout]});await check(true);`
  );
}
