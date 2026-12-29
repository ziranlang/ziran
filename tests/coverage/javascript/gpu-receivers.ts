import type { secureBrowser } from "./secure-browser.ts";
// Compare WebIDL receiver validation with argument conversion. The foreign method
// must reject the live canvas context before reading descriptors or coercing numbers.
// This exercises dispatch and error realms without submitting any GPU commands.
const start = `const canvas=window.document.createElement('canvas');const ctx=canvas.getContext('webgpu') as GPUCanvasContext;const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);try{const child=frame.contentWindow as Window & typeof globalThis;const valid=child.GPUCanvasContext.prototype.getConfiguration;print(Reflect.apply(valid,ctx,[])===null,ctx.canvas===canvas);let reads=0;const number={valueOf(){reads++;return 1;}};const text={toString(){reads++;return 'validation';}};const descriptor={get label(){reads++;return 'probe';}};const sequence={*[Symbol.iterator](){reads++;yield ctx;}};`;
const end = `let returned=false;try{const result=Reflect.apply(method,ctx,args);returned=true;await result;print('accepted');}catch(e){print(returned,e instanceof child.TypeError,e instanceof window.TypeError,(e as Error).name);}print(reads,ctx.getConfiguration()===null);}finally{frame.remove();}`;

export function gpuReceivers({ run }: ReturnType<typeof secureBrowser>) {
  function methods(
    owner: string,
    examples: Record<string, string>,
    implementation = owner
  ) {
    for (const [key, args] of Object.entries(examples)) {
      run(
        owner + "." + key,
        start +
          `const method=child.${implementation}.prototype.${key};const args:unknown[]=[${args}];` +
          end
      );
    }
  }
  methods("GPUAdapter", { requestDevice: "descriptor" });
  methods("GPUDevice", {
    createBindGroup: "descriptor",
    createBindGroupLayout: "descriptor",
    createBuffer: "descriptor",
    createCommandEncoder: "descriptor",
    createComputePipeline: "descriptor",
    createComputePipelineAsync: "descriptor",
    createPipelineLayout: "descriptor",
    createQuerySet: "descriptor",
    createRenderBundleEncoder: "descriptor",
    createRenderPipeline: "descriptor",
    createRenderPipelineAsync: "descriptor",
    createSampler: "descriptor",
    createShaderModule: "descriptor",
    createTexture: "descriptor",
    importExternalTexture: "descriptor",
    destroy: "",
    pushErrorScope: "text",
    popErrorScope: ""
  });
  methods("GPUQueue", {
    submit: "sequence",
    onSubmittedWorkDone: "",
    writeBuffer: "ctx,number,new Uint8Array(4)",
    writeTexture: "{texture:ctx},new Uint8Array(4),{},[1,1]",
    copyExternalImageToTexture: "{source:canvas},{texture:ctx},[1,1]"
  });
  methods("GPUBuffer", {
    destroy: "",
    unmap: "",
    getMappedRange: "number",
    mapAsync: "number"
  });
  methods("GPUTexture", { createView: "descriptor", destroy: "" });
  methods("GPUQuerySet", { destroy: "" });
  methods("GPUShaderModule", { getCompilationInfo: "" });
  methods("GPUCommandEncoder", {
    beginComputePass: "descriptor",
    beginRenderPass: "descriptor",
    clearBuffer: "ctx,number",
    copyBufferToBuffer: "ctx,0,ctx,0,4",
    copyBufferToTexture: "{buffer:ctx},{texture:ctx},[1,1]",
    copyTextureToBuffer: "{texture:ctx},{buffer:ctx},[1,1]",
    copyTextureToTexture: "{texture:ctx},{texture:ctx},[1,1]",
    finish: "descriptor",
    resolveQuerySet: "ctx,0,1,ctx,0"
  });
  methods("GPUComputePassEncoder", {
    dispatchWorkgroups: "number",
    dispatchWorkgroupsIndirect: "ctx,0",
    end: "",
    setPipeline: "ctx"
  });
  methods("GPURenderPassEncoder", {
    beginOcclusionQuery: "number",
    end: "",
    endOcclusionQuery: "",
    executeBundles: "sequence",
    setBlendConstant: "[number,0,0,1]",
    setScissorRect: "number,0,1,1",
    setStencilReference: "number",
    setViewport: "number,0,1,1,0,1"
  });
  methods("GPURenderBundleEncoder", { finish: "descriptor" });
  methods(
    "GPUDebugCommandsMixin",
    { insertDebugMarker: "text", popDebugGroup: "", pushDebugGroup: "text" },
    "GPUCommandEncoder"
  );
  methods(
    "GPUBindingCommandsMixin",
    { setBindGroup: "number,null" },
    "GPUComputePassEncoder"
  );
  methods("GPUPipelineBase", { getBindGroupLayout: "number" }, "GPUComputePipeline");
  methods(
    "GPURenderCommandsMixin",
    {
      draw: "number",
      drawIndexed: "number",
      drawIndexedIndirect: "ctx,0",
      drawIndirect: "ctx,0",
      setIndexBuffer: "ctx,'uint16'",
      setPipeline: "ctx",
      setVertexBuffer: "number,null"
    },
    "GPURenderPassEncoder"
  );
}
