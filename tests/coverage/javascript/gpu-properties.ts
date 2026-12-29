import type { secureBrowser } from "./secure-browser.ts";
// Test WebIDL property access across frames. A method from one realm accepts a
// genuine canvas context from the other. The same object cannot be treated as a
// device, buffer or limits object, even if JavaScript supplies a named property.
// No adapter limits or rendering results are inferred from rejection.
const start = `const canvas=window.document.createElement('canvas');const ctx=canvas.getContext('webgpu') as GPUCanvasContext;const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);try{const child=frame.contentWindow as Window & typeof globalThis;const control=child.GPUCanvasContext.prototype;print(Reflect.get(control,'canvas',ctx)===canvas);`;
const end = `}finally{frame.remove();}`;

export function gpuProperties({ run }: ReturnType<typeof secureBrowser>) {
  function getters(owner: string, fields: string[], implementation = owner) {
    for (const key of fields) {
      const body = `const proto=child.${implementation}.prototype;const descriptor=Object.getOwnPropertyDescriptor(proto,'${key}')!;print(typeof descriptor.get,typeof descriptor.set,descriptor.enumerable,descriptor.configurable);let reads=0;Object.defineProperty(ctx,'${key}',{get(){reads++;return 0;},configurable:true});let returned=false;try{const value=Reflect.get(proto,'${key}',ctx);returned=true;await value;print('accepted');}catch(e){print(returned,(e as Error).name,e instanceof child.TypeError,e instanceof window.TypeError);}print(reads,Reflect.deleteProperty(ctx,'${key}'),ctx.canvas===canvas);`;
      run(owner + "." + key, start + body + end);
    }
  }
  getters("GPUAdapter", ["features", "info", "limits"]);
  getters("GPUAdapterInfo", [
    "architecture",
    "description",
    "device",
    "isFallbackAdapter",
    "subgroupMaxSize",
    "subgroupMinSize",
    "vendor"
  ]);
  getters("GPUDevice", ["adapterInfo", "features", "limits", "lost", "queue"]);
  getters("GPUDeviceLostInfo", ["message", "reason"]);
  getters("GPUBuffer", ["mapState", "size", "usage"]);
  getters("GPUQuerySet", ["count", "type"]);
  getters("GPUTexture", [
    "depthOrArrayLayers",
    "dimension",
    "format",
    "height",
    "mipLevelCount",
    "sampleCount",
    "usage",
    "width"
  ]);
  getters("GPUCompilationInfo", ["messages"]);
  getters("GPUCompilationMessage", [
    "length",
    "lineNum",
    "linePos",
    "message",
    "offset",
    "type"
  ]);
  getters("GPUSupportedLimits", [
    "maxBindGroups",
    "maxBindGroupsPlusVertexBuffers",
    "maxBindingsPerBindGroup",
    "maxBufferSize",
    "maxColorAttachmentBytesPerSample",
    "maxColorAttachments",
    "maxComputeInvocationsPerWorkgroup",
    "maxComputeWorkgroupSizeX",
    "maxComputeWorkgroupSizeY",
    "maxComputeWorkgroupSizeZ",
    "maxComputeWorkgroupStorageSize",
    "maxComputeWorkgroupsPerDimension",
    "maxDynamicStorageBuffersPerPipelineLayout",
    "maxDynamicUniformBuffersPerPipelineLayout",
    "maxInterStageShaderVariables",
    "maxSampledTexturesPerShaderStage",
    "maxSamplersPerShaderStage",
    "maxStorageBufferBindingSize",
    "maxStorageBuffersPerShaderStage",
    "maxStorageTexturesPerShaderStage",
    "maxTextureArrayLayers",
    "maxTextureDimension1D",
    "maxTextureDimension2D",
    "maxTextureDimension3D",
    "maxUniformBufferBindingSize",
    "maxUniformBuffersPerShaderStage",
    "maxVertexAttributes",
    "maxVertexBufferArrayStride",
    "maxVertexBuffers",
    "minStorageBufferOffsetAlignment",
    "minUniformBufferOffsetAlignment"
  ]);
  run(
    "GPUObjectBase.label",
    start +
      `const proto=child.GPUBuffer.prototype;let conversions=0;const value={toString(){conversions++;return 'label';}};try{Reflect.set(proto,'label',value,ctx);}catch(e){print((e as Error).name,e instanceof child.TypeError);}print(conversions,Object.hasOwn(ctx,'label'));` +
      end
  );
  run(
    "GPUDevice.onuncapturederror",
    start +
      `const target=new window.EventTarget();const proto=child.GPUDevice.prototype;let calls=0;try{Reflect.set(proto,'onuncapturederror',()=>calls++,target);}catch(e){print((e as Error).name,e instanceof child.TypeError);}target.dispatchEvent(new window.GPUUncapturedErrorEvent('uncapturederror',{error:new window.GPUValidationError('local')}));print(calls,Object.hasOwn(target,'onuncapturederror'));` +
      end
  );
  run(
    "GPUSupportedFeatures.forEach",
    start +
      `const languages=window.navigator.gpu.wgslLanguageFeatures;let count=0;const visit=()=>count++;Reflect.apply(child.WGSLLanguageFeatures.prototype.forEach,languages,[visit]);print(count===languages.size);count=0;try{Reflect.apply(child.GPUSupportedFeatures.prototype.forEach,languages,[visit]);}catch(e){print((e as Error).name,e instanceof child.TypeError);}print(count);` +
      end
  );
}
