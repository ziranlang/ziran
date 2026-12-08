interface ServiceExports extends WebAssembly.Exports {
  memory: WebAssembly.Memory;
  zx_c_capacity: () => number;
  zx_c_request: () => number;
  zx_c_reply: () => number;
  zx_c_call: (length: number) => number;
}

const maxCapacity = 1024 * 1024;

export async function prepareCService(url: URL) {
  const response = await fetch(url);
  if (!response.ok) {
    throw Error(`cannot load C service (${response.status}): ${url.pathname}`);
  }
  const { instance } = await WebAssembly.instantiate(await response.arrayBuffer());
  const exports = instance.exports as ServiceExports;
  if (
    !(exports.memory instanceof WebAssembly.Memory) ||
    typeof exports.zx_c_request !== "function" ||
    typeof exports.zx_c_reply !== "function" ||
    typeof exports.zx_c_capacity !== "function" ||
    typeof exports.zx_c_call !== "function"
  ) {
    throw Error(`invalid C service exports: ${url.pathname}`);
  }
  const input = exports.zx_c_request(),
    output = exports.zx_c_reply(),
    capacity = exports.zx_c_capacity();
  const size = exports.memory.buffer.byteLength;
  if (
    !Number.isInteger(capacity) ||
    capacity < 1 ||
    capacity > maxCapacity ||
    !Number.isInteger(input) ||
    !Number.isInteger(output) ||
    input < 0 ||
    output < 0 ||
    input > size - capacity ||
    output > size - capacity ||
    Math.abs(input - output) < capacity
  ) {
    throw Error(`invalid C service buffers: ${url.pathname}`);
  }
  const encoder = new TextEncoder(),
    decoder = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true });
  let active: ServiceExports | undefined = exports;

  return {
    call(request: string): string | undefined {
      const service = active;
      if (
        service === undefined ||
        typeof request !== "string" ||
        request.length > capacity
      ) {
        return undefined;
      }
      let requestSize = capacity;
      let replySize = 0;
      try {
        const buffer = new Uint8Array(service.memory.buffer, input, capacity);
        const { read, written } = encoder.encodeInto(request, buffer);
        requestSize = written;
        if (read !== request.length) {
          return undefined;
        }
        replySize = capacity;
        const length = service.zx_c_call(written);
        if (!Number.isInteger(length) || length < 0 || length > capacity) {
          return undefined;
        }
        const reply = decoder.decode(
          new Uint8Array(service.memory.buffer, output, length)
        );
        replySize = length;
        return reply;
      } catch {
        return undefined;
      } finally {
        // A provider may grow memory, which detaches earlier views.
        const memory = service.memory.buffer;
        new Uint8Array(memory, input, requestSize).fill(0);
        new Uint8Array(memory, output, replySize).fill(0);
      }
    },
    dispose() {
      if (active !== undefined) {
        const memory = active.memory.buffer;
        new Uint8Array(memory, input, capacity).fill(0);
        new Uint8Array(memory, output, capacity).fill(0);
        active = undefined;
      }
    }
  };
}
