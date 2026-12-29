import type { secureBrowser } from "./secure-browser.ts";

const gpu = `const gpu=window.navigator.gpu;`;
const canvas = `const canvas=window.document.createElement('canvas');const ctx=canvas.getContext('webgpu') as GPUCanvasContext;`;
const validation = `const error=new window.GPUValidationError('invalid binding');`;

export function gpuBrowser({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "NavigatorGPU.gpu",
    gpu + `print(gpu===window.navigator.gpu,gpu instanceof window.GPU);`
  );
  group("GPU", gpu, {
    "": `print(gpu instanceof window.GPU,gpu.getPreferredCanvasFormat());`,
    prototype: `print(Object.getPrototypeOf(gpu)===window.GPU.prototype,gpu.constructor===window.GPU);`,
    getPreferredCanvasFormat: `const format=gpu.getPreferredCanvasFormat();print(format,format===gpu.getPreferredCanvasFormat());`,
    requestAdapter: `const adapter=await gpu.requestAdapter();print(adapter===null,adapter instanceof window.GPUAdapter);`,
    wgslLanguageFeatures: `const features=gpu.wgslLanguageFeatures;print(features===gpu.wgslLanguageFeatures,features.size===Array.from(features).length);`
  });
  group("GPURequestAdapterOptions", gpu, {
    powerPreference: `const adapter=await gpu.requestAdapter({powerPreference:'low-power'});print(adapter===null,adapter instanceof window.GPUAdapter);`,
    forceFallbackAdapter: `const adapter=await gpu.requestAdapter({forceFallbackAdapter:false});print(adapter===null,adapter instanceof window.GPUAdapter);`
  });
  group("WGSLLanguageFeatures", gpu + `const features=gpu.wgslLanguageFeatures;`, {
    "": `print(features instanceof window.WGSLLanguageFeatures,features.has('not_a_wgsl_feature'));`,
    prototype: `print(Object.getPrototypeOf(features)===window.WGSLLanguageFeatures.prototype,features.constructor===window.WGSLLanguageFeatures);`,
    forEach: `const keys:string[]=[];features.forEach((value,key,set)=>{if(value===key&&set===features)keys.push(key);});print(keys.length===features.size,keys.every(k=>features.has(k)));`
  });
  group("GPUCanvasContext", canvas, {
    "": `print(ctx instanceof window.GPUCanvasContext,canvas.getContext('webgpu')===ctx);`,
    prototype: `print(Object.getPrototypeOf(ctx)===window.GPUCanvasContext.prototype,ctx.constructor===window.GPUCanvasContext);`,
    canvas: `print(ctx.canvas===canvas);canvas.width=17;print(ctx.canvas.width);`,
    getConfiguration: `print(ctx.getConfiguration()===null);`,
    getCurrentTexture: `try{ctx.getCurrentTexture();}catch(e){print((e as Error).name);}`,
    unconfigure: `ctx.unconfigure();ctx.unconfigure();print(ctx.getConfiguration()===null);`
  });
  for (const name of [
    "GPUValidationError",
    "GPUInternalError",
    "GPUOutOfMemoryError"
  ]) {
    group(name, `const error=new window.${name}('detail');`, {
      "": `print(error instanceof window.${name},error.message);`,
      prototype: `print(Object.getPrototypeOf(error)===window.${name}.prototype,Object.getPrototypeOf(window.${name}.prototype)===window.GPUError.prototype);`
    });
  }
  group("GPUError", validation, {
    "": `print(error instanceof window.GPUError,error.message);`,
    prototype: `print(window.GPUError.prototype.isPrototypeOf(error),Object.getPrototypeOf(window.GPUValidationError.prototype)===window.GPUError.prototype);`,
    message: `print(error.message,new window.GPUOutOfMemoryError('allocation').message);`
  });
  group(
    "GPUPipelineError",
    `const error=new window.GPUPipelineError('invalid shader',{reason:'validation'});`,
    {
      "": `print(error instanceof window.GPUPipelineError,error.message);`,
      prototype: `print(Object.getPrototypeOf(error)===window.GPUPipelineError.prototype,error instanceof window.DOMException);`,
      reason: `print(error.reason,error.name);`
    }
  );
  run(
    "GPUPipelineErrorInit.reason",
    `const error=new window.GPUPipelineError('internal error',{reason:'internal'});print(error.reason,error.message);`
  );
  group(
    "GPUUncapturedErrorEvent",
    validation +
      `const event=new window.GPUUncapturedErrorEvent('uncapturederror',{error});`,
    {
      "": `print(event instanceof window.GPUUncapturedErrorEvent,event.type);`,
      prototype: `print(Object.getPrototypeOf(event)===window.GPUUncapturedErrorEvent.prototype,event instanceof window.Event);`,
      error: `print(event.error===error,event.error.message);`
    }
  );
  run(
    "GPUUncapturedErrorEventInit.error",
    validation +
      `const e=new window.GPUUncapturedErrorEvent('uncapturederror',{error,cancelable:true});print(e.error===error,e.cancelable);`
  );
}
