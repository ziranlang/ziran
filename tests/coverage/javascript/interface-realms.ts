import type { secureBrowser } from "./secure-browser.ts";
// Only constructor and prototype entries are covered here. Instances of these
// interfaces come from their platform APIs, even though their globals are functions.
const interfaces = [
  "AuthenticatorAssertionResponse",
  "AuthenticatorAttestationResponse",
  "AuthenticatorResponse",
  "CookieStoreManager",
  "DigitalCredential",
  "Gamepad",
  "GamepadButton",
  "GamepadHapticActuator",
  "GeolocationCoordinates",
  "GeolocationPosition",
  "GPUAdapter",
  "GPUAdapterInfo",
  "GPUBindGroup",
  "GPUBindGroupLayout",
  "GPUBuffer",
  "GPUCommandBuffer",
  "GPUCommandEncoder",
  "GPUCompilationInfo",
  "GPUCompilationMessage",
  "GPUComputePassEncoder",
  "GPUComputePipeline",
  "GPUDevice",
  "GPUDeviceLostInfo",
  "GPUExternalTexture",
  "GPUPipelineLayout",
  "GPUQuerySet",
  "GPUQueue",
  "GPURenderBundle",
  "GPURenderBundleEncoder",
  "GPURenderPassEncoder",
  "GPURenderPipeline",
  "GPUSampler",
  "GPUShaderModule",
  "GPUSupportedFeatures",
  "GPUSupportedLimits",
  "GPUTexture",
  "GPUTextureView",
  "MIDIAccess",
  "MIDIInput",
  "MIDIInputMap",
  "MIDIOutput",
  "MIDIOutputMap",
  "MIDIPort",
  "NavigationPreloadManager",
  "PaymentAddress",
  "PaymentResponse",
  "PerformanceEventTiming",
  "PublicKeyCredential",
  "PushManager",
  "PushSubscription",
  "PushSubscriptionOptions",
  "ServiceWorker",
  "ServiceWorkerRegistration",
  "SpeechSynthesisVoice",
  "WebTransportBidirectionalStream"
];

export function interfaceRealms({ group }: ReturnType<typeof secureBrowser>) {
  for (const name of interfaces) {
    group(name, `const C=window.${name};`, {
      "": `print(C.name,C.length);try{Reflect.construct(C,[]);}catch(e){print((e as Error).name,e instanceof window.TypeError);}try{Reflect.apply(C,window,[]);}catch(e){print((e as Error).name,e instanceof window.TypeError);}`,
      prototype: `const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);try{const child=frame.contentWindow as Window & typeof globalThis;const local=C.prototype;const other=child.${name}.prototype;const base=Object.getPrototypeOf(local);const foreignBase=Object.getPrototypeOf(other);print(local.constructor===C,other.constructor===child.${name},local!==other);print(base.constructor.name,base!==foreignBase,base.isPrototypeOf(local),base.isPrototypeOf(other));print(Object.prototype.toString.call(local),Reflect.set(C,'prototype',other),C.prototype===local);}finally{frame.remove();}`
    });
  }
}
