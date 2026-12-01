/* zx2wasm's budget and builtin-output imports. Shared by Node and workers. */
(function (root) {
  function floatText(value, single) {
    if (Number.isNaN(value)) return 'nan';
    if (!Number.isFinite(value)) return value < 0 ? '-inf' : 'inf';
    let scientific;
    for (let precision = 1; precision <= 17; precision++) {
      scientific = value.toExponential(precision - 1);
      if (single ? Math.fround(Number(scientific)) === value : Number(scientific) === value) break;
    }
    if (Object.is(value, -0)) scientific = '-' + scientific;
    const [coefficient, power] = scientific.split('e');
    const negative = coefficient.startsWith('-');
    const digits = coefficient.replace(/[-.]/g, '').replace(/0+$/, '') || '0';
    const point = Number(power) + 1;
    const text = point <= 0 ? '0.' + '0'.repeat(-point) + digits
      : point >= digits.length ? digits + '0'.repeat(point - digits.length)
        : digits.slice(0, point) + '.' + digits.slice(point);
    return ((negative ? '-' : '') + text).slice(0, 63);
  }
  class ZxGuestFailure extends Error {
    constructor(message, status) { super(message); this.name = 'ZxGuestFailure'; this.status = status; }
  }
  function capabilities(module) {
    const sections = module ? WebAssembly.Module.customSections(module, 'zxhost') : [];
    if (sections.length === 0) return [];
    const bytes = new Uint8Array(sections[0]);
    let at = 0;
    const uleb = () => { let value = 0, shift = 0, byte; do { byte = bytes[at++]; value += (byte & 127) * 2 ** shift; shift += 7; } while (byte & 128); return value; };
    const name = () => { const length = uleb(); const text = new TextDecoder().decode(bytes.subarray(at, at + length)); at += length; return text; };
    const table = [];
    for (let count = uleb(); count > 0; count--) table.push({module: name(), function: name(), parameters: uleb()});
    return table;
  }
  function create(output) {
    let memory;
    let table = [];
    let failure = null;
    const encoder = new TextEncoder();
    const bits = new DataView(new ArrayBuffer(8));
    const budget = new WebAssembly.Global({value: 'i64', mutable: true}, 10000000n);
    return {
      imports: {zx: {budget, overrun() { if (failure) throw failure; throw Error('Execution budget exceeded'); },
        host_i64(index, value) {
          let text;
          switch (index >>> 0) {
            case 0xffffffff: {
              const handle = BigInt.asUintN(64, value);
              const address = Number(handle & 0xffffffffn), length = Number(handle >> 32n);
              if (!memory || address + length > memory.buffer.byteLength) throw Error('Invalid output string');
              output(new Uint8Array(memory.buffer, address, length));
              return 0n;
            }
            case 0xfffffffe: text = BigInt.asIntN(64, value).toString(); break;
            case 0xfffffffd: text = BigInt.asUintN(64, value).toString(); break;
            case 0xfffffffc: bits.setBigInt64(0, value, true); text = floatText(bits.getFloat64(0, true), false); break;
            case 0xfffffffb: bits.setUint32(0, Number(value & 0xffffffffn), true); text = floatText(bits.getFloat32(0, true), true); break;
            case 0xfffffffa: text = value ? 'true' : 'false'; break;
            default: throw Error('Unknown host capability');
          }
          output(encoder.encode(text));
          return 0n;
        },
        host(index, record) {
          if (failure) throw failure;
          const capability = table[index >>> 0];
          if (!capability) throw Error('Unbound host capability ' + (index >>> 0));
          if ((capability.module !== 'guest_process' && capability.module !== 'std_guest_process') ||
              capability.function !== 'FailHost' || capability.parameters !== 2) {
            throw Error('Unbound host capability ' + capability.module + ':' + capability.function);
          }
          const view = new DataView(memory.buffer);
          const image = view.getUint32(record, true);
          const start = Number(view.getBigUint64(image, true)), length = Number(view.getBigUint64(image + 8, true));
          const status = Number(view.getBigUint64(record + 16, true) & 0xffffffffn);
          if (status < 1 || status > 255) return 0;
          failure = new ZxGuestFailure(new TextDecoder().decode(new Uint8Array(memory.buffer, image + start, length)), status);
          budget.value = 0n;
          throw failure;
        }}},
      attach(instance, module) { memory = instance.exports.memory; table = capabilities(module); },
      resetBudget() { if (!failure) budget.value = 10000000n; },
    };
  }
  create.ZxGuestFailure = ZxGuestFailure;
  root.matrixABI = create;
  if (typeof module !== 'undefined') module.exports = create;
})(globalThis);
