// Dynamic values in linear memory compared with a plain model that goes through
// every address: copies that overlap, freed and reused blocks, resizing, growth and
// values across the borders of the pages by which the memory counts them.
import { LinearMemory } from "../../src/platform/web/typed.ts";

const memory = new LinearMemory();
const model = new Map<number, unknown>();
let seed = 5,
  checks = 0;
const random = (limit: number) => {
  seed = (Math.imul(seed, 1103515245) + 12345) >>> 0;
  return (seed >>> 8) % limit;
};
const equal = (actual: unknown, expected: unknown, what: string) => {
  checks++;
  if (actual !== expected) {
    throw Error(`${what}: ${actual}, not ${expected}`);
  }
};
// Live allocations record the requested byte length, even within a size class.
{
  const heap = new LinearMemory(memory.trap);
  const size = (address: number) => heap.view.getUint32(address - 4, true);
  equal(size(heap.alloc(0)), 0, "empty allocation");
  const a = heap.zeroed(7, 11);
  const b = heap.alloc(82);
  equal(size(a), 77, "zeroed length");
  equal(heap.resize(a, 100), a, "grow in place");
  equal(size(a), 100, "grown length");
  equal(heap.resize(a, 9), a, "shrink in place");
  equal(heap.resize(a, 0xffffffff), 0, "impossible growth");
  equal(size(a), 9, "length after failed growth");
  const moved = heap.resize(a, 129);
  equal(size(moved), 129, "moved length");
  equal(heap.alloc(95), a, "reuse freed slot");
  equal(size(a), 95, "reused length");
  equal(size(b), 82, "independent allocation");
}

// Older browsers lack the accessor entirely. Import a fresh module under
// those conditions so a startup error cannot hide behind the module cache.
const descriptor = Object.getOwnPropertyDescriptor(ArrayBuffer.prototype, "resizable");
try {
  Reflect.deleteProperty(ArrayBuffer.prototype, "resizable");
  const source = new URL("../../src/platform/web/views.ts?fixed", import.meta.url);
  const fixed = await import(source.href);
  const view = new Uint8Array(8);
  equal(fixed.typedArrayResizable(view), false, "fixed buffer");
  equal(fixed.typedArrayTracks(view), false, "fixed view");
  equal(fixed.typedArrayExtent(view), 8, "fixed view length");
} finally {
  if (descriptor) {
    Object.defineProperty(ArrayBuffer.prototype, "resizable", descriptor);
  }
}
if (descriptor) {
  const views = await import("../../src/platform/web/views.ts");
  const buffer = new ArrayBuffer(8, { maxByteLength: 16 });
  equal(views.typedArrayResizable(new Uint8Array(buffer)), true, "resizable buffer");
  equal(views.typedArrayTracks(new Uint8Array(buffer)), true, "tracking view");
  equal(views.typedArrayTracks(new Uint8Array(buffer, 0, 4)), false, "fixed length");
}

const check = (at: number, size: number) => {
  for (let address = at; address < at + size; address += 4) {
    equal(memory.loadValue(address), model.get(address) ?? 0, `address ${address}`);
  }
};

// A count that is too low would lose a value without a word.
const pages = (memory as unknown as { refPages: Map<number, number> }).refPages;
const countPages = () => {
  const counted = new Map<number, number>();
  for (const address of memory.refs.keys()) {
    counted.set(address >>> 10, (counted.get(address >>> 10) ?? 0) + 1);
  }
  equal(pages.size, counted.size, "pages with values");
  for (const [page, count] of counted) {
    equal(pages.get(page), count, `values on page ${page}`);
  }
};

const store = (address: number, value: unknown) => {
  memory.storeValue(address, value);
  model.set(address, value);
};
const forget = (at: number, size: number) => {
  for (let address = at; address < at + size; address++) {
    model.delete(address);
  }
};
const copy = (to: number, from: number, size: number) => {
  const moved = Array.from({ length: size / 4 }, (_, i) => model.get(from + 4 * i));
  memory.copy(to, from, size);
  moved.forEach((value, i) =>
    value === undefined ? model.delete(to + 4 * i) : model.set(to + 4 * i, value)
  );
};
const allocate = (size: number) => {
  const at = memory.alloc(size);
  memory.bytes.fill(0, at, at + size);
  forget(at, size);
  return { at, size };
};

const blocks: { at: number; size: number }[] = [];
let grown = 0,
  reused = 0,
  resized = 0,
  overlapped = 0;
const freed = new Set<number>();
for (let step = 0; step < 30000; step++) {
  const action = random(12);
  const before = memory.bytes.length;
  if (action < 2 || blocks.length < 4) {
    const block = allocate(16 * (1 + random(random(20) ? 40 : 600)));
    reused += Number(freed.delete(block.at));
    blocks.push(block);
  } else if (action < 6) {
    const block = blocks[random(blocks.length)];
    store(block.at + 4 * random(block.size / 4), step);
  } else if (action < 8) {
    const from = blocks[random(blocks.length)],
      to = blocks[random(blocks.length)];
    copy(to.at, from.at, 4 * (1 + random(Math.min(from.size, to.size) / 4)));
    check(to.at, to.size);
  } else if (action < 10) {
    // Within one block, forwards and backwards.
    const block = blocks[random(blocks.length)];
    const size = 4 * (1 + random(block.size / 4));
    const room = (block.size - size) / 4 + 1;
    const from = 4 * random(room),
      to = 4 * random(room);
    overlapped += Number(from !== to && Math.abs(from - to) < size);
    copy(block.at + to, block.at + from, size);
    check(block.at, block.size);
  } else if (action === 10) {
    const block = blocks[random(blocks.length)];
    const size = block.size * 2;
    const values = Array.from({ length: block.size / 4 }, (_, i) =>
      model.get(block.at + 4 * i)
    );
    if (size < 40000) {
      const at = memory.resize(block.at, size);
      if (at !== block.at) {
        resized++;
        forget(block.at, block.size);
        // Like realloc, which leaves the new part as it is: clear it.
        memory.bytes.fill(0, at + block.size, at + size);
        forget(at, size);
        values.forEach(
          (value, i) => value !== undefined && model.set(at + 4 * i, value)
        );
        block.at = at;
      } else {
        memory.bytes.fill(0, at + block.size, at + size);
        forget(at + block.size, size - block.size);
      }
      block.size = size;
      check(block.at, block.size);
    }
  } else {
    const [block] = blocks.splice(random(blocks.length), 1);
    memory.free(block.at);
    freed.add(block.at);
    for (const address of memory.refs.keys()) {
      if (address >= block.at && address < block.at + block.size) {
        throw Error("a freed block still holds a value");
      }
    }
  }
  grown += Number(memory.bytes.length > before);
  if (step % 50 === 0) {
    countPages();
  }
}
for (const block of blocks) {
  check(block.at, block.size);
}

// Values over a page border, at each offset, also beside each other.
for (let offset = -6; offset <= 6; offset++) {
  const { at } = allocate(8192);
  const other = allocate(8192);
  const border = ((at >>> 10) + 2) << 10;
  memory.storeValue(border + offset, "near");
  memory.storeValue(border + offset + 4, "next");
  countPages();
  const start = border + offset - at;
  memory.copy(other.at, at, 8192);
  equal(memory.loadValue(other.at + start), "near", `copied from border ${offset}`);
  equal(memory.loadValue(other.at + start + 4), "next", `copied beside it ${offset}`);
  // A copy of exactly these bytes, and one that ends just before them.
  memory.copy(other.at + 4096, border + offset, 4);
  equal(memory.loadValue(other.at + 4096), "near", `copied alone ${offset}`);
  memory.copy(at + 1, at, start);
  memory.free(at);
  countPages();
  equal(memory.loadValue(other.at + start), "near", `kept after free ${offset}`);
  memory.free(other.at);
}
// The last value of a page goes, comes back and goes again.
const last = allocate(4096);
for (let round = 0; round < 3; round++) {
  memory.storeValue(last.at + 2048, round);
  memory.storeValue(last.at + 2048, round + 1);
  countPages();
  equal(memory.loadValue(last.at + 2048), round + 1, "last value of a page");
  memory.free(last.at);
  countPages();
  equal(memory.alloc(4096), last.at, "reused block");
}
for (const size of [0, 1, 47, 48, 49, 5000]) {
  const at = memory.alloc(size + 1);
  memory.bytes.fill(65, at, at + size);
  memory.bytes[at + size] = 0;
  equal(memory.length(at), size, "length");
}
for (const [name, count] of Object.entries({ grown, reused, resized, overlapped })) {
  if (!count) {
    throw Error(`never ${name}`);
  }
}
console.log(
  `PASS web memory: ${checks} checks, ${overlapped} overlapping copies, ${resized} moved, ${reused} reused, ${grown} growths`
);
