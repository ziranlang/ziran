import { print } from "ziran";

function rejects(action: () => unknown) {
  try {
    action();
  } catch (error) {
    if ((error as Error).name === "TypeError") {
      return;
    }
    throw error;
  }
  throw Error("Expected TypeError");
}

export function main() {
  const w = window as any;
  for (const type of [
    w.GPUValidationError,
    w.GPUInternalError,
    w.GPUOutOfMemoryError
  ]) {
    const error = new type(42);
    if (
      Object.getPrototypeOf(error) !== type.prototype ||
      !(error instanceof w.GPUError) ||
      error.message !== "42"
    ) {
      throw Error("GPUError inheritance");
    }
    const event = new w.GPUUncapturedErrorEvent("test", {
      error,
      bubbles: true,
      cancelable: true,
      composed: true
    });
    event.preventDefault();
    if (
      !(event instanceof w.Event) ||
      event.error !== error ||
      event.type !== "test" ||
      !event.bubbles ||
      !event.composed ||
      !event.defaultPrevented ||
      event.isTrusted
    ) {
      throw Error("GPU event state");
    }
    rejects(() => new type());
  }
  for (const reason of ["internal", "validation"]) {
    const error = new w.GPUPipelineError("shader", { reason });
    if (
      !(error instanceof w.DOMException) ||
      error.name !== "GPUPipelineError" ||
      error.message !== "shader" ||
      error.reason !== reason ||
      error.code !== 0
    ) {
      throw Error("GPU pipeline exception");
    }
  }
  rejects(() => new w.GPUError());
  rejects(() => new w.GPUPipelineError("", { reason: "other" }));
  rejects(
    () =>
      new w.GPUUncapturedErrorEvent("test", {
        error: Object.create(w.GPUError.prototype)
      })
  );
  if (
    w.GPUMapMode.WRITE !== 2 ||
    w.GPUShaderStage.COMPUTE !== 4 ||
    w.GPUBufferUsage.QUERY_RESOLVE !== 512 ||
    w.GPUTextureUsage.RENDER_ATTACHMENT !== 16 ||
    w.GPUColorWrite.ALL !== 15
  ) {
    throw Error("GPU flags");
  }
  const descriptor = Object.getOwnPropertyDescriptor(w.GPUBufferUsage, "UNIFORM");
  if (
    !descriptor ||
    descriptor.value !== 64 ||
    !descriptor.enumerable ||
    descriptor.writable ||
    descriptor.configurable
  ) {
    throw Error("GPU constant descriptor");
  }
  print("GPU errors and flags passed");
}
