// The Streams standard for pages that Ziran's own engine shows. dom_library.h runs this
// file when a page first asks for one of the classes that it returns.
const states = new WeakMap();
const ILLEGAL = "Illegal invocation";

/** The hidden state of OBJECT, which has to be of one of KINDS. */
function own(object, ...kinds) {
  const state = states.get(object);
  if (!state || !kinds.includes(state.kind)) {
    throw new TypeError(ILLEGAL);
  }
  return state;
}

function make(Class, state) {
  const object = Object.create(Class.prototype);
  state.self = object;
  states.set(object, state);
  return object;
}

function attempt(action) {
  try {
    return Promise.resolve(action());
  } catch (error) {
    return Promise.reject(error);
  }
}

function deferred() {
  const result = {};
  result.promise = new Promise((resolve, reject) => {
    result.resolve = resolve;
    result.reject = reject;
  });
  return result;
}

const settled = (value) => ({
  promise: Promise.resolve(value),
  resolve() {},
  reject() {}
});
const failed = (error) => {
  const promise = Promise.reject(error);
  promise.catch(() => {});
  return { promise, resolve() {}, reject() {} };
};
const quiet = (promise) => (promise.catch(() => {}), promise);

function callback(object, name, owner) {
  const value = object?.[name];
  if (value === undefined) {
    return undefined;
  }
  if (typeof value !== "function") {
    throw new TypeError(`The ${name} property is not a function.`);
  }
  return (...args) => value.apply(owner ?? object, args);
}

function dictionary(value, what) {
  if (value === undefined || value === null) {
    return {};
  }
  if (typeof value !== "object" && typeof value !== "function") {
    throw new TypeError(`The ${what} is not an object.`);
  }
  return value;
}

function strategyOf(value, mark) {
  const strategy = dictionary(value, "queuing strategy");
  const limit = strategy.highWaterMark;
  const size = strategy.size;
  if (size !== undefined && typeof size !== "function") {
    throw new TypeError("The size property is not a function.");
  }
  const high = limit === undefined ? mark : Number(limit);
  if (Number.isNaN(high) || high < 0) {
    throw new RangeError("Invalid highWaterMark");
  }
  return { high, size };
}

function chunkSize(size, chunk) {
  const result = size ? Number(size(chunk)) : 1;
  if (!(result >= 0 && result < Infinity)) {
    throw new RangeError("The size of a chunk has to be a finite number.");
  }
  return result;
}

// ---- Readable streams

const locked = (stream) => stream.reader !== undefined;

function readableClose(stream) {
  stream.state = "closed";
  const reader = stream.reader;
  if (reader) {
    reader.closed.resolve(undefined);
    if (reader.kind === "reader") {
      for (const request of reader.requests.splice(0)) {
        request.close();
      }
    }
  }
}

function readableError(stream, error) {
  stream.state = "errored";
  stream.error = error;
  const reader = stream.reader;
  if (reader) {
    reader.closed.reject(error);
    quiet(reader.closed.promise);
    for (const request of reader.requests.splice(0)) {
      request.error(error);
    }
  }
}

function readableCancel(stream, reason) {
  stream.disturbed = true;
  if (stream.state === "closed") {
    return Promise.resolve(undefined);
  }
  if (stream.state === "errored") {
    return Promise.reject(stream.error);
  }
  readableClose(stream);
  if (stream.reader?.kind === "byob") {
    for (const request of stream.reader.requests.splice(0)) {
      request.close(undefined);
    }
  }
  return stream.controller.cancelSteps(reason).then(() => undefined);
}

function resetQueue(controller) {
  controller.queue = [];
  controller.total = 0;
}

function readableDesired(controller) {
  const state = controller.stream.state;
  return state === "errored"
    ? null
    : state === "closed"
      ? 0
      : controller.high - controller.total;
}

function controllerError(controller, error) {
  if (controller.stream.state !== "readable") {
    return;
  }
  controller.pending = [];
  dropRequest(controller);
  resetQueue(controller);
  controller.pull = controller.cancel = controller.size = undefined;
  readableError(controller.stream, error);
}

function mayTake(controller) {
  return (
    !controller.closing &&
    controller.stream.state === "readable" &&
    (controller.kind === "bytes" || !controller.closing)
  );
}

function pullIfNeeded(controller) {
  const { stream } = controller;
  if (!mayTake(controller) || !controller.started) {
    return;
  }
  if (!(stream.reader?.requests.length > 0) && !(readableDesired(controller) > 0)) {
    return;
  }
  if (controller.pulling) {
    controller.again = true;
    return;
  }
  controller.pulling = true;
  attempt(() => controller.pull?.(controller.self)).then(
    () => {
      controller.pulling = false;
      if (controller.again) {
        controller.again = false;
        pullIfNeeded(controller);
      }
    },
    (error) => controllerError(controller, error)
  );
}

function startController(controller, start) {
  const result = start?.(controller.self);
  Promise.resolve(result).then(
    () => {
      controller.started = true;
      pullIfNeeded(controller);
    },
    (error) => controllerError(controller, error)
  );
}

function cancelSteps(reason) {
  this.pending = [];
  dropRequest(this);
  resetQueue(this);
  const { cancel } = this;
  this.pull = this.cancel = this.size = undefined;
  return attempt(() => cancel?.(reason));
}

function defaultRead(request) {
  if (this.queue.length) {
    const { value, size } = this.queue.shift();
    this.total = Math.max(0, this.total - size);
    if (this.closing && !this.queue.length) {
      this.pull = this.cancel = this.size = undefined;
      readableClose(this.stream);
    } else {
      pullIfNeeded(this);
    }
    request.chunk(value);
  } else {
    this.stream.reader.requests.push(request);
    pullIfNeeded(this);
  }
}

function defaultEnqueue(controller, chunk) {
  const { stream } = controller;
  if (stream.reader?.requests.length) {
    stream.reader.requests.shift().chunk(chunk);
  } else {
    try {
      const size = chunkSize(controller.size, chunk);
      controller.queue.push({ value: chunk, size });
      controller.total += size;
    } catch (error) {
      controllerError(controller, error);
      throw error;
    }
  }
  pullIfNeeded(controller);
}

function defaultClose(controller) {
  controller.closing = true;
  if (!controller.queue.length) {
    controller.pull = controller.cancel = controller.size = undefined;
    readableClose(controller.stream);
  }
}

function setUpDefault(stream, { start, pull, cancel }, high, size) {
  const controller = {
    kind: "default",
    stream,
    queue: [],
    total: 0,
    high,
    size,
    pull,
    cancel,
    cancelSteps,
    read: defaultRead
  };
  stream.controller = controller;
  make(ReadableStreamDefaultController, controller);
  startController(controller, start);
}

function newReadable(source, high = 1, size = undefined) {
  const stream = { kind: "readable", state: "readable" };
  make(ReadableStream, stream);
  setUpDefault(stream, source, high, size);
  return stream;
}

function acquire(stream, kind) {
  if (locked(stream)) {
    throw new TypeError("The stream is locked to a reader.");
  }
  const byob = kind === "byob";
  if (byob && stream.controller.kind !== "bytes") {
    throw new TypeError("Only a stream of bytes has a reader for buffers.");
  }
  const reader = { kind, stream, requests: [] };
  reader.closed =
    stream.state === "readable"
      ? deferred()
      : stream.state === "closed"
        ? settled(undefined)
        : failed(stream.error);
  quiet(reader.closed.promise);
  stream.reader = reader;
  return reader;
}

function readerRead(reader, request) {
  const { stream } = reader;
  stream.disturbed = true;
  if (stream.state === "closed") {
    request.close();
  } else if (stream.state === "errored") {
    request.error(stream.error);
  } else {
    stream.controller.read(request);
  }
}

function readerRelease(reader) {
  const { stream } = reader;
  if (!stream) {
    return;
  }
  const error = new TypeError("The reader was released.");
  if (stream.state === "readable") {
    reader.closed.reject(error);
  } else {
    reader.closed = failed(error);
  }
  quiet(reader.closed.promise);
  const { controller } = stream;
  if (controller.pending?.length) {
    controller.pending = [{ ...controller.pending[0], kind: "none" }];
    if (controller.request) {
      controller.request.pull = controller.pending[0];
    }
  }
  stream.reader = undefined;
  reader.stream = undefined;
  for (const request of reader.requests.splice(0)) {
    request.error(error);
  }
}

const promiseRequest = () => {
  const result = deferred();
  return {
    promise: result.promise,
    chunk: (value) => result.resolve({ value, done: false }),
    close: (value) => result.resolve({ value, done: true }),
    error: (error) => result.reject(error)
  };
};

function tee(stream) {
  const reader = acquire(stream, "reader");
  const canceled = deferred();
  const reasons = [];
  let reading = false;
  let again = false;
  const branches = [];
  const live = () => branches.filter((branch) => !branch.canceled);
  const pull = () => {
    if (reading) {
      again = true;
      return;
    }
    reading = true;
    readerRead(reader, {
      chunk: (value) =>
        queueMicrotask(() => {
          again = false;
          // Each branch of a byte stream takes over the memory of its chunk.
          const copy =
            stream.controller.kind === "bytes" && !branches[0].canceled
              ? value.slice()
              : value;
          for (const branch of live()) {
            branch.enqueue(branch === branches[1] ? copy : value);
          }
          reading = false;
          if (again) {
            pull();
          }
        }),
      close: () => {
        reading = false;
        for (const branch of live()) {
          branch.close();
        }
        if (live().length) {
          canceled.resolve(undefined);
        }
      },
      error: () => {
        reading = false;
      }
    });
  };
  for (let i = 0; i < 2; i++) {
    const source = {
      pull,
      cancel(reason) {
        branches[i].canceled = true;
        reasons[i] = reason;
        if (branches[1 - i].canceled) {
          canceled.resolve(readableCancel(stream, [reasons[0], reasons[1]]));
        }
        return canceled.promise;
      }
    };
    let made;
    if (stream.controller.kind === "bytes") {
      made = { kind: "readable", state: "readable" };
      make(ReadableStream, made);
      setUpBytes(made, source, 0, undefined);
      branches.push({
        stream: made,
        enqueue: (value) => bytesEnqueue(made.controller, value),
        close: () => bytesClose(made.controller)
      });
    } else {
      made = newReadable(source);
      branches.push({
        stream: made,
        enqueue: (value) =>
          mayTake(made.controller) && defaultEnqueue(made.controller, value),
        close: () => mayTake(made.controller) && defaultClose(made.controller)
      });
    }
  }
  reader.closed.promise.catch((error) => {
    for (const branch of branches) {
      controllerError(branch.stream.controller, error);
    }
    if (live().length) {
      canceled.resolve(undefined);
    }
  });
  return branches.map((branch) => branch.stream.self);
}

const iterators = new WeakMap();
const AsyncIterator = Object.getPrototypeOf(
  Object.getPrototypeOf(async function* () {}).prototype
);
const iteratorPrototype = Object.setPrototypeOf(
  {
    next() {
      const state = iterators.get(this);
      if (!state) {
        return Promise.reject(new TypeError(ILLEGAL));
      }
      const step = () => {
        if (state.done) {
          return Promise.resolve({ value: undefined, done: true });
        }
        const request = promiseRequest();
        readerRead(state.reader, request);
        return request.promise.then(
          (result) => {
            if (result.done) {
              state.done = true;
              readerRelease(state.reader);
            }
            return result;
          },
          (error) => {
            state.done = true;
            readerRelease(state.reader);
            throw error;
          }
        );
      };
      state.last = state.last ? state.last.then(step, step) : step();
      return state.last;
    },
    return(value) {
      const state = iterators.get(this);
      if (!state) {
        return Promise.reject(new TypeError(ILLEGAL));
      }
      const step = () => {
        if (state.done) {
          return Promise.resolve({ value, done: true });
        }
        state.done = true;
        const result = state.keep
          ? Promise.resolve()
          : readableCancel(state.reader.stream, value);
        readerRelease(state.reader);
        return result.then(() => ({ value, done: true }));
      };
      state.last = state.last ? state.last.then(step, step) : step();
      return state.last;
    }
  },
  AsyncIterator
);

function fromIterable(iterable) {
  const method = iterable?.[Symbol.asyncIterator] ?? iterable?.[Symbol.iterator];
  if (typeof method !== "function") {
    throw new TypeError("ReadableStream.from needs an iterable value.");
  }
  const iterator = method.call(iterable);
  const next = iterator.next;
  const stream = newReadable(
    {
      pull: () =>
        attempt(() => next.call(iterator)).then(async (result) => {
          if (Object(result) !== result) {
            throw new TypeError("The iterator gave no object.");
          }
          if (result.done) {
            defaultClose(stream.controller);
          } else {
            defaultEnqueue(stream.controller, await result.value);
          }
        }),
      cancel: async (reason) => {
        const end = iterator.return;
        if (end !== undefined && end !== null) {
          const result = await end.call(iterator, reason);
          if (Object(result) !== result) {
            throw new TypeError("The iterator gave no object.");
          }
        }
      }
    },
    0
  );
  return stream.self;
}

class ReadableStream {
  constructor(underlyingSource, strategy) {
    if (underlyingSource === null) {
      throw new TypeError("The underlying source is not an object.");
    }
    const source = dictionary(underlyingSource, "underlying source");
    const type = source.type === undefined ? undefined : String(source.type);
    if (type !== undefined && type !== "bytes") {
      throw new TypeError(`Invalid type of an underlying source: ${type}`);
    }
    const actions = {
      start: callback(source, "start"),
      pull: callback(source, "pull"),
      cancel: callback(source, "cancel")
    };
    const stream = { kind: "readable", state: "readable", self: this };
    states.set(this, stream);
    if (type === "bytes") {
      const options = strategyOf(strategy, 0);
      if (options.size) {
        throw new RangeError("A stream of bytes has no size function.");
      }
      const chunk = source.autoAllocateChunkSize;
      if (chunk !== undefined && !(Number(chunk) > 0)) {
        throw new TypeError("autoAllocateChunkSize has to be above 0.");
      }
      setUpBytes(
        stream,
        actions,
        options.high,
        chunk === undefined ? chunk : Number(chunk)
      );
    } else {
      const options = strategyOf(strategy, 1);
      setUpDefault(stream, actions, options.high, options.size);
    }
  }
  static from(asyncIterable) {
    return fromIterable(asyncIterable);
  }
  get locked() {
    return locked(own(this, "readable"));
  }
  cancel(reason) {
    return attempt(() => {
      const stream = own(this, "readable");
      if (locked(stream)) {
        throw new TypeError("Cannot cancel a locked stream.");
      }
      return readableCancel(stream, reason);
    });
  }
  getReader(options) {
    const stream = own(this, "readable");
    const mode = dictionary(options, "options").mode;
    if (mode === undefined) {
      return new ReadableStreamDefaultReader(this);
    }
    if (String(mode) !== "byob") {
      throw new TypeError(`Invalid reader mode: ${mode}`);
    }
    return stream && new ReadableStreamBYOBReader(this);
  }
  pipeThrough(transform, options) {
    const stream = own(this, "readable");
    const { readable, writable } = dictionary(transform, "transform");
    own(readable, "readable");
    const target = own(writable, "writable");
    const choices = pipeOptions(options);
    if (locked(stream) || target.writer) {
      throw new TypeError("Cannot pipe a locked stream.");
    }
    quiet(pipe(stream, target, choices));
    return readable;
  }
  pipeTo(destination, options) {
    return attempt(() => {
      const stream = own(this, "readable");
      const target = own(destination, "writable");
      const choices = pipeOptions(options);
      if (locked(stream) || target.writer) {
        throw new TypeError("Cannot pipe a locked stream.");
      }
      return pipe(stream, target, choices);
    });
  }
  tee() {
    return tee(own(this, "readable"));
  }
  values(options) {
    const stream = own(this, "readable");
    const keep = Boolean(dictionary(options, "options").preventCancel);
    const iterator = Object.create(iteratorPrototype);
    iterators.set(iterator, { reader: acquire(stream, "reader"), keep });
    return iterator;
  }
}

class ReadableStreamDefaultReader {
  constructor(stream) {
    const reader = acquire(own(stream, "readable"), "reader");
    reader.self = this;
    states.set(this, reader);
  }
  get closed() {
    const reader = states.get(this);
    return reader?.kind === "reader"
      ? reader.closed.promise
      : Promise.reject(new TypeError(ILLEGAL));
  }
  cancel(reason) {
    return attempt(() => readerCancel(own(this, "reader"), reason));
  }
  read() {
    return attempt(() => {
      const reader = own(this, "reader");
      released(reader);
      const request = promiseRequest();
      readerRead(reader, request);
      return request.promise;
    });
  }
  releaseLock() {
    readerRelease(own(this, "reader"));
  }
}

function released(reader) {
  if (!reader.stream) {
    throw new TypeError("The reader was released.");
  }
}

function readerCancel(reader, reason) {
  released(reader);
  return readableCancel(reader.stream, reason);
}

class ReadableStreamDefaultController {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get desiredSize() {
    return readableDesired(own(this, "default"));
  }
  close() {
    const controller = own(this, "default");
    if (!mayTake(controller)) {
      throw new TypeError("The stream is closing or closed.");
    }
    defaultClose(controller);
  }
  enqueue(chunk) {
    const controller = own(this, "default");
    if (!mayTake(controller)) {
      throw new TypeError("The stream is closing or closed.");
    }
    defaultEnqueue(controller, chunk);
  }
  error(error) {
    controllerError(own(this, "default"), error);
  }
}

// ---- Streams of bytes

const viewName = (view) => Object.prototype.toString.call(view).slice(8, -1);
const constructors = { DataView };
for (const Type of [
  Int8Array,
  Uint8Array,
  Uint8ClampedArray,
  Int16Array,
  Uint16Array,
  Int32Array,
  Uint32Array,
  Float32Array,
  Float64Array,
  BigInt64Array,
  BigUint64Array
]) {
  constructors[Type.name] = Type;
}

function dropRequest(controller) {
  const { request } = controller;
  if (request) {
    request.controller = undefined;
    request.view = null;
    controller.request = undefined;
  }
}

function setUpBytes(stream, { start, pull, cancel }, high, chunk) {
  const controller = {
    kind: "bytes",
    stream,
    queue: [],
    total: 0,
    high,
    chunk,
    pull,
    cancel,
    cancelSteps,
    pending: [],
    read: bytesRead
  };
  stream.controller = controller;
  make(ReadableByteStreamController, controller);
  startController(controller, start);
}

function takeChunk(controller) {
  const { buffer, offset, length } = controller.queue.shift();
  controller.total -= length;
  if (controller.closing && !controller.total) {
    finishBytes(controller);
  } else {
    pullIfNeeded(controller);
  }
  return new Uint8Array(buffer, offset, length);
}

function finishBytes(controller) {
  controller.pull = controller.cancel = undefined;
  readableClose(controller.stream);
}

function bytesRead(request) {
  if (this.total > 0) {
    request.chunk(takeChunk(this));
    return;
  }
  if (this.chunk !== undefined) {
    this.pending.push({
      kind: "default",
      buffer: new ArrayBuffer(this.chunk),
      offset: 0,
      length: this.chunk,
      filled: 0,
      minimum: 1,
      width: 1,
      type: Uint8Array
    });
  }
  this.stream.reader.requests.push(request);
  pullIfNeeded(this);
}

function fill(controller, into) {
  const limit = into.filled + Math.min(controller.total, into.length - into.filled);
  const aligned = limit - (limit % into.width);
  const ready = aligned >= into.minimum;
  let left = (ready ? aligned : limit) - into.filled;
  while (left > 0) {
    const head = controller.queue[0];
    const size = Math.min(left, head.length);
    new Uint8Array(into.buffer, into.offset + into.filled, size).set(
      new Uint8Array(head.buffer, head.offset, size)
    );
    if (size === head.length) {
      controller.queue.shift();
    } else {
      head.offset += size;
      head.length -= size;
    }
    controller.total -= size;
    into.filled += size;
    left -= size;
  }
  return ready;
}

const filledView = (into) =>
  new into.type(into.buffer.transfer(), into.offset, into.filled / into.width);

function commit(controller, into) {
  const { reader, state } = controller.stream;
  const done = state === "closed";
  const view = filledView(into);
  const request = reader.requests.shift();
  if (done) {
    request.close(view);
  } else {
    request.chunk(view);
  }
}

function serve(controller) {
  const ready = [];
  while (controller.pending.length && controller.total > 0) {
    if (!fill(controller, controller.pending[0])) {
      break;
    }
    ready.push(controller.pending.shift());
    dropRequest(controller);
  }
  for (const into of ready) {
    commit(controller, into);
  }
}

function drain(controller) {
  if (!controller.total && controller.closing) {
    finishBytes(controller);
  } else {
    pullIfNeeded(controller);
  }
}

function bytesEnqueue(controller, view) {
  if (!mayTake(controller)) {
    return;
  }
  const { byteOffset: offset, byteLength: length } = view;
  if (view.buffer.detached) {
    throw new TypeError("The buffer of the chunk is detached.");
  }
  const buffer = view.buffer.transfer();
  const first = controller.pending[0];
  if (first) {
    if (first.buffer.detached) {
      throw new TypeError("The buffer of the request is detached.");
    }
    dropRequest(controller);
    first.buffer = first.buffer.transfer();
    if (first.kind === "none") {
      if (first.filled) {
        queueBytes(
          controller,
          first.buffer.slice(first.offset, first.offset + first.filled)
        );
      }
      controller.pending.shift();
    }
  }
  const { reader } = controller.stream;
  if (reader?.kind === "reader") {
    while (reader.requests.length && controller.total > 0) {
      reader.requests.shift().chunk(takeChunk(controller));
    }
    if (reader.requests.length) {
      if (controller.pending.length) {
        controller.pending.shift();
      }
      reader.requests.shift().chunk(new Uint8Array(buffer, offset, length));
    } else {
      queueBytes(controller, buffer, offset, length);
    }
  } else {
    queueBytes(controller, buffer, offset, length);
    if (reader?.kind === "byob") {
      serve(controller);
    }
  }
  pullIfNeeded(controller);
}

function queueBytes(controller, buffer, offset = 0, length = buffer.byteLength) {
  controller.queue.push({ buffer, offset, length });
  controller.total += length;
}

function bytesClose(controller) {
  if (!mayTake(controller)) {
    return;
  }
  if (controller.total > 0) {
    controller.closing = true;
    return;
  }
  const first = controller.pending[0];
  if (first && first.filled % first.width) {
    const error = new TypeError("The stream ended inside an element.");
    controllerError(controller, error);
    throw error;
  }
  finishBytes(controller);
}

function bytesPullInto(controller, view, minimum, request) {
  const type = constructors[viewName(view)] ?? view.constructor;
  const width = type.BYTES_PER_ELEMENT ?? 1;
  const { byteOffset: offset, byteLength: length } = view;
  const into = {
    kind: "byob",
    buffer: view.buffer.transfer(),
    offset,
    length,
    filled: 0,
    minimum: minimum * width,
    width,
    type
  };
  const { reader, state } = controller.stream;
  if (controller.pending.length) {
    controller.pending.push(into);
    reader.requests.push(request);
    return;
  }
  if (state === "closed") {
    request.close(new type(into.buffer, offset, 0));
    return;
  }
  if (controller.total > 0) {
    if (fill(controller, into)) {
      const result = filledView(into);
      drain(controller);
      request.chunk(result);
      return;
    }
    if (controller.closing) {
      const error = new TypeError("The stream ended inside an element.");
      controllerError(controller, error);
      request.error(error);
      return;
    }
  }
  controller.pending.push(into);
  reader.requests.push(request);
  pullIfNeeded(controller);
}

function respond(controller, bytes, view) {
  const into = controller.pending[0];
  const closed = controller.stream.state === "closed";
  if (view) {
    if (view.buffer.detached) {
      throw new TypeError("The buffer of the view is detached.");
    }
    if (closed ? bytes !== 0 : bytes === 0) {
      throw new TypeError("Invalid length of the view.");
    }
    if (
      into.offset + into.filled !== view.byteOffset ||
      into.buffer.byteLength !== view.buffer.byteLength ||
      into.filled + bytes > into.length
    ) {
      throw new RangeError("The view is not the place that was asked for.");
    }
    into.buffer = view.buffer.transfer();
  } else {
    if (closed ? bytes !== 0 : bytes === 0) {
      throw new TypeError("Invalid number of bytes.");
    }
    if (into.filled + bytes > into.length) {
      throw new RangeError("More bytes than the view has.");
    }
    into.buffer = into.buffer.transfer();
  }
  dropRequest(controller);
  if (closed) {
    if (into.kind === "none") {
      controller.pending.shift();
    }
    while (
      controller.stream.reader?.kind === "byob" &&
      controller.stream.reader.requests.length
    ) {
      commit(controller, controller.pending.shift());
    }
  } else {
    into.filled += bytes;
    if (into.kind === "none") {
      if (into.filled) {
        queueBytes(
          controller,
          into.buffer.slice(into.offset, into.offset + into.filled)
        );
      }
      controller.pending.shift();
      if (controller.stream.reader?.kind === "byob") {
        serve(controller);
      }
    } else if (into.filled >= into.minimum) {
      controller.pending.shift();
      const rest = into.filled % into.width;
      if (rest) {
        const end = into.offset + into.filled;
        queueBytes(controller, into.buffer.slice(end - rest, end));
        into.filled -= rest;
      }
      commit(controller, into);
      if (controller.stream.reader?.kind === "byob") {
        serve(controller);
      }
    }
  }
  pullIfNeeded(controller);
}

class ReadableByteStreamController {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get byobRequest() {
    const controller = own(this, "bytes");
    const into = controller.pending[0];
    if (!controller.request && into) {
      controller.request = {
        kind: "request",
        controller,
        view: new Uint8Array(
          into.buffer,
          into.offset + into.filled,
          into.length - into.filled
        )
      };
      make(ReadableStreamBYOBRequest, controller.request);
    }
    return controller.request?.self ?? null;
  }
  get desiredSize() {
    return readableDesired(own(this, "bytes"));
  }
  close() {
    const controller = own(this, "bytes");
    if (!mayTake(controller)) {
      throw new TypeError("The stream is closing or closed.");
    }
    bytesClose(controller);
  }
  enqueue(chunk) {
    const controller = own(this, "bytes");
    if (!ArrayBuffer.isView(chunk)) {
      throw new TypeError("A chunk of bytes has to be a view of a buffer.");
    }
    if (!chunk.byteLength || !chunk.buffer.byteLength) {
      throw new TypeError("The chunk is empty.");
    }
    if (!mayTake(controller)) {
      throw new TypeError("The stream is closing or closed.");
    }
    bytesEnqueue(controller, chunk);
  }
  error(error) {
    controllerError(own(this, "bytes"), error);
  }
}

class ReadableStreamBYOBRequest {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get view() {
    return own(this, "request").view;
  }
  respond(bytesWritten) {
    const request = own(this, "request");
    const bytes = Number(bytesWritten);
    if (!Number.isFinite(bytes) || bytes < 0) {
      throw new TypeError("Invalid number of bytes.");
    }
    if (!request.controller) {
      throw new TypeError("The request was answered.");
    }
    if (request.view.buffer.detached) {
      throw new TypeError("The buffer of the request is detached.");
    }
    respond(request.controller, Math.trunc(bytes));
  }
  respondWithNewView(view) {
    const request = own(this, "request");
    if (!ArrayBuffer.isView(view)) {
      throw new TypeError("Expected a view of a buffer.");
    }
    if (!request.controller) {
      throw new TypeError("The request was answered.");
    }
    respond(request.controller, view.byteLength, view);
  }
}

class ReadableStreamBYOBReader {
  constructor(stream) {
    const reader = acquire(own(stream, "readable"), "byob");
    reader.self = this;
    states.set(this, reader);
  }
  get closed() {
    const reader = states.get(this);
    return reader?.kind === "byob"
      ? reader.closed.promise
      : Promise.reject(new TypeError(ILLEGAL));
  }
  cancel(reason) {
    return attempt(() => readerCancel(own(this, "byob"), reason));
  }
  read(view, options) {
    return attempt(() => {
      const reader = own(this, "byob");
      if (!ArrayBuffer.isView(view)) {
        throw new TypeError("Expected a view of a buffer.");
      }
      const least = dictionary(options, "options").min;
      const minimum = least === undefined ? 1 : Math.trunc(Number(least));
      if (!view.byteLength || view.buffer.detached) {
        throw new TypeError("The view is empty.");
      }
      if (!(minimum > 0)) {
        throw new TypeError("min has to be above 0.");
      }
      if (minimum > (view.length ?? view.byteLength)) {
        throw new RangeError("min is above the length of the view.");
      }
      released(reader);
      const { stream } = reader;
      stream.disturbed = true;
      if (stream.state === "errored") {
        throw stream.error;
      }
      const request = promiseRequest();
      bytesPullInto(stream.controller, view, minimum, request);
      return request.promise;
    });
  }
  releaseLock() {
    readerRelease(own(this, "byob"));
  }
}

// ---- Writable streams

const CLOSE = Symbol("close");
const ending = (stream) =>
  stream.closeRequest !== undefined || stream.closeRunning !== undefined;

function writableDesired(stream) {
  return stream.state === "errored" || stream.state === "erroring"
    ? null
    : stream.state === "closed"
      ? 0
      : stream.controller.high - stream.controller.total;
}

function writerReady(writer, error) {
  quiet(writer.ready.promise);
  writer.ready.reject(error);
  writer.ready = failed(error);
}

function backpressure(stream, value) {
  if (stream.writer && value !== stream.backpressure) {
    if (value) {
      stream.writer.ready = deferred();
    } else {
      stream.writer.ready.resolve(undefined);
    }
  }
  stream.backpressure = value;
}

function startErroring(stream, reason) {
  stream.state = "erroring";
  stream.error = reason;
  if (stream.writer) {
    writerReady(stream.writer, reason);
  }
  if (!stream.writeRunning && !stream.closeRunning && stream.controller.started) {
    finishErroring(stream);
  }
}

function rejectRest(stream) {
  if (stream.closeRequest) {
    stream.closeRequest.reject(stream.error);
    stream.closeRequest = undefined;
  }
  if (stream.writer) {
    stream.writer.closed.reject(stream.error);
    quiet(stream.writer.closed.promise);
  }
}

function finishErroring(stream) {
  stream.state = "errored";
  resetQueue(stream.controller);
  for (const write of stream.writes.splice(0)) {
    write.reject(stream.error);
  }
  const { aborting } = stream;
  stream.aborting = undefined;
  if (!aborting) {
    rejectRest(stream);
    return;
  }
  if (aborting.already) {
    aborting.reject(stream.error);
    rejectRest(stream);
    return;
  }
  const { abort } = stream.controller;
  clearSink(stream.controller);
  attempt(() => abort?.(aborting.reason)).then(
    () => {
      aborting.resolve(undefined);
      rejectRest(stream);
    },
    (error) => {
      aborting.reject(error);
      rejectRest(stream);
    }
  );
}

function clearSink(controller) {
  controller.write = controller.close = controller.abort = controller.size = undefined;
}

function rejection(stream, error) {
  if (stream.state === "writable") {
    startErroring(stream, error);
  } else {
    finishErroring(stream);
  }
}

function writableAbort(stream, reason) {
  if (stream.state === "closed" || stream.state === "errored") {
    return Promise.resolve(undefined);
  }
  stream.controller.abortion.abort(reason);
  if (stream.state === "closed" || stream.state === "errored") {
    return Promise.resolve(undefined);
  }
  if (stream.aborting) {
    return stream.aborting.promise;
  }
  const already = stream.state === "erroring";
  stream.aborting = { ...deferred(), reason: already ? undefined : reason, already };
  const { promise } = stream.aborting;
  if (!already) {
    startErroring(stream, reason);
  }
  return promise;
}

function writableClose(stream) {
  if (stream.state === "closed" || stream.state === "errored") {
    return Promise.reject(new TypeError("The stream is closed."));
  }
  if (ending(stream)) {
    return Promise.reject(new TypeError("The stream is closing."));
  }
  const request = deferred();
  stream.closeRequest = request;
  if (stream.writer && stream.backpressure && stream.state === "writable") {
    stream.writer.ready.resolve(undefined);
  }
  stream.controller.queue.push({ value: CLOSE, size: 0 });
  advance(stream.controller);
  return request.promise;
}

function finishClose(stream) {
  stream.closeRunning.resolve(undefined);
  stream.closeRunning = undefined;
  if (stream.state === "erroring") {
    stream.error = undefined;
    stream.aborting?.resolve(undefined);
    stream.aborting = undefined;
  }
  stream.state = "closed";
  stream.writer?.closed.resolve(undefined);
}

function advance(controller) {
  const { stream } = controller;
  if (!controller.started || stream.writeRunning) {
    return;
  }
  if (stream.state === "erroring") {
    finishErroring(stream);
    return;
  }
  if (!controller.queue.length) {
    return;
  }
  const { value } = controller.queue[0];
  if (value === CLOSE) {
    stream.closeRunning = stream.closeRequest;
    stream.closeRequest = undefined;
    controller.queue.shift();
    const { close } = controller;
    clearSink(controller);
    attempt(() => close?.()).then(
      () => finishClose(stream),
      (error) => {
        stream.closeRunning.reject(error);
        stream.closeRunning = undefined;
        stream.aborting?.reject(error);
        stream.aborting = undefined;
        rejection(stream, error);
      }
    );
    return;
  }
  stream.writeRunning = stream.writes.shift();
  attempt(() => controller.write?.(value, controller.self)).then(
    () => {
      stream.writeRunning.resolve(undefined);
      stream.writeRunning = undefined;
      const { size } = controller.queue.shift();
      controller.total = Math.max(0, controller.total - size);
      if (!ending(stream) && stream.state === "writable") {
        backpressure(stream, controller.high - controller.total <= 0);
      }
      advance(controller);
    },
    (error) => {
      if (stream.state === "writable") {
        clearSink(controller);
      }
      stream.writeRunning.reject(error);
      stream.writeRunning = undefined;
      rejection(stream, error);
    }
  );
}

function setUpWritable(stream, { start, write, close, abort }, high, size) {
  const controller = {
    kind: "sink",
    stream,
    queue: [],
    total: 0,
    abortion: new AbortController(),
    high,
    size,
    write,
    close,
    abort
  };
  stream.controller = controller;
  make(WritableStreamDefaultController, controller);
  backpressure(stream, high <= 0);
  Promise.resolve(start?.(controller.self)).then(
    () => {
      controller.started = true;
      advance(controller);
    },
    (error) => {
      controller.started = true;
      rejection(stream, error);
    }
  );
}

function newWritable(sink, high = 1, size = undefined) {
  const stream = { kind: "writable", state: "writable", writes: [] };
  make(WritableStream, stream);
  setUpWritable(stream, sink, high, size);
  return stream;
}

function acquireWriter(stream) {
  if (stream.writer) {
    throw new TypeError("The stream is locked to a writer.");
  }
  const { state, error } = stream;
  const writer = { kind: "writer", stream };
  writer.ready =
    state === "writable"
      ? !ending(stream) && stream.backpressure
        ? deferred()
        : settled(undefined)
      : state === "closed"
        ? settled(undefined)
        : failed(error);
  writer.closed =
    state === "closed"
      ? settled(undefined)
      : state === "errored"
        ? failed(error)
        : deferred();
  stream.writer = writer;
  return writer;
}

function writerWrite(writer, chunk) {
  const { stream } = writer;
  const { controller } = stream;
  let size = 1;
  try {
    size = chunkSize(controller.size, chunk);
  } catch (error) {
    if (stream.state === "writable") {
      clearSink(controller);
      startErroring(stream, error);
    }
  }
  if (stream !== writer.stream) {
    return Promise.reject(new TypeError("The writer was released."));
  }
  if (stream.state === "errored") {
    return Promise.reject(stream.error);
  }
  if (ending(stream) || stream.state === "closed") {
    return Promise.reject(new TypeError("The stream is closing or closed."));
  }
  if (stream.state === "erroring") {
    return Promise.reject(stream.error);
  }
  const request = deferred();
  stream.writes.push(request);
  controller.queue.push({ value: chunk, size });
  controller.total += size;
  backpressure(stream, controller.high - controller.total <= 0);
  advance(controller);
  return request.promise;
}

function writerRelease(writer) {
  const { stream } = writer;
  if (!stream) {
    return;
  }
  const error = new TypeError("The writer was released.");
  writerReady(writer, error);
  quiet(writer.ready.promise);
  if (stream.state === "writable" || stream.state === "erroring") {
    quiet(writer.closed.promise);
    writer.closed.reject(error);
  } else {
    writer.closed = failed(error);
  }
  stream.writer = undefined;
  writer.stream = undefined;
}

class WritableStream {
  constructor(underlyingSink, strategy) {
    if (underlyingSink === null) {
      throw new TypeError("The underlying sink is not an object.");
    }
    const sink = dictionary(underlyingSink, "underlying sink");
    if (sink.type !== undefined) {
      throw new RangeError("The type of an underlying sink is reserved.");
    }
    const actions = {
      start: callback(sink, "start"),
      write: callback(sink, "write"),
      close: callback(sink, "close"),
      abort: callback(sink, "abort")
    };
    const { high, size } = strategyOf(strategy, 1);
    const stream = { kind: "writable", state: "writable", writes: [], self: this };
    states.set(this, stream);
    setUpWritable(stream, actions, high, size);
  }
  get locked() {
    return own(this, "writable").writer !== undefined;
  }
  abort(reason) {
    return attempt(() => {
      const stream = own(this, "writable");
      if (stream.writer) {
        throw new TypeError("Cannot abort a locked stream.");
      }
      return writableAbort(stream, reason);
    });
  }
  close() {
    return attempt(() => {
      const stream = own(this, "writable");
      if (stream.writer) {
        throw new TypeError("Cannot close a locked stream.");
      }
      return writableClose(stream);
    });
  }
  getWriter() {
    own(this, "writable");
    return new WritableStreamDefaultWriter(this);
  }
}

class WritableStreamDefaultWriter {
  constructor(stream) {
    const writer = acquireWriter(own(stream, "writable"));
    writer.self = this;
    states.set(this, writer);
    quiet(writer.closed.promise);
  }
  get closed() {
    const writer = states.get(this);
    return writer?.kind === "writer"
      ? writer.closed.promise
      : Promise.reject(new TypeError(ILLEGAL));
  }
  get desiredSize() {
    const writer = own(this, "writer");
    if (!writer.stream) {
      throw new TypeError("The writer was released.");
    }
    return writableDesired(writer.stream);
  }
  get ready() {
    const writer = states.get(this);
    return writer?.kind === "writer"
      ? writer.ready.promise
      : Promise.reject(new TypeError(ILLEGAL));
  }
  abort(reason) {
    return attempt(() => writableAbort(writing(own(this, "writer")), reason));
  }
  close() {
    return attempt(() => writableClose(writing(own(this, "writer"))));
  }
  releaseLock() {
    writerRelease(own(this, "writer"));
  }
  write(chunk) {
    return attempt(() => {
      const writer = own(this, "writer");
      writing(writer);
      return writerWrite(writer, chunk);
    });
  }
}

function writing(writer) {
  if (!writer.stream) {
    throw new TypeError("The writer was released.");
  }
  return writer.stream;
}

class WritableStreamDefaultController {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get signal() {
    return own(this, "sink").abortion.signal;
  }
  error(error) {
    const controller = own(this, "sink");
    if (controller.stream.state === "writable") {
      clearSink(controller);
      startErroring(controller.stream, error);
    }
  }
}

// ---- Pipes

function pipeOptions(value) {
  const options = dictionary(value, "options");
  const preventAbort = Boolean(options.preventAbort);
  const preventCancel = Boolean(options.preventCancel);
  const preventClose = Boolean(options.preventClose);
  const { signal } = options;
  if (signal !== undefined && !(signal instanceof AbortSignal)) {
    throw new TypeError("The signal is not an AbortSignal.");
  }
  return { preventAbort, preventCancel, preventClose, signal };
}

function pipe(source, target, { preventAbort, preventCancel, preventClose, signal }) {
  const reader = acquire(source, "reader");
  const writer = acquireWriter(target);
  quiet(writer.closed.promise);
  source.disturbed = true;
  const result = deferred();
  let stopping = false;
  let current = Promise.resolve();

  const end = (isError, error) => {
    writerRelease(writer);
    readerRelease(reader);
    signal?.removeEventListener("abort", stop);
    if (isError) {
      result.reject(error);
    } else {
      result.resolve(undefined);
    }
  };
  const written = () => {
    const last = current;
    const next = () => (last === current ? undefined : written());
    return last.then(next, next);
  };
  const shutdown = (action, isError, error) => {
    if (stopping) {
      return;
    }
    stopping = true;
    const run = () =>
      action
        ? action().then(
            () => end(isError, error),
            (other) => end(true, other)
          )
        : end(isError, error);
    if (target.state === "writable" && !ending(target)) {
      written().then(run);
    } else {
      run();
    }
  };
  const stop = () => {
    const { reason } = signal;
    const actions = [];
    if (!preventAbort) {
      actions.push(() =>
        target.state === "writable" ? writableAbort(target, reason) : Promise.resolve()
      );
    }
    if (!preventCancel) {
      actions.push(() =>
        source.state === "readable" ? readableCancel(source, reason) : Promise.resolve()
      );
    }
    shutdown(() => Promise.all(actions.map((action) => action())), true, reason);
  };
  if (signal) {
    if (signal.aborted) {
      stop();
      return result.promise;
    }
    signal.addEventListener("abort", stop);
  }

  const sourceFailed = (error) =>
    preventAbort
      ? shutdown(undefined, true, error)
      : shutdown(() => writableAbort(target, error), true, error);
  const targetFailed = (error) =>
    preventCancel
      ? shutdown(undefined, true, error)
      : shutdown(() => readableCancel(source, error), true, error);
  const sourceClosed = () =>
    preventClose
      ? shutdown()
      : shutdown(() =>
          ending(target) || target.state === "closed"
            ? Promise.resolve()
            : target.state === "errored"
              ? Promise.reject(target.error)
              : writableClose(target)
        );
  if (source.state === "errored") {
    sourceFailed(source.error);
  } else {
    reader.closed.promise.catch(sourceFailed);
  }
  if (target.state === "errored") {
    targetFailed(target.error);
  } else {
    writer.closed.promise.catch(targetFailed);
  }
  if (source.state === "closed") {
    sourceClosed();
  } else {
    reader.closed.promise.then(sourceClosed, () => {});
  }
  if (ending(target) || target.state === "closed") {
    targetFailed(new TypeError("The destination is closed."));
  }

  const step = () => {
    if (stopping) {
      return;
    }
    writer.ready.promise.then(
      () => {
        if (stopping) {
          return;
        }
        readerRead(reader, {
          chunk: (value) => {
            current = quiet(writerWrite(writer, value)).catch(() => {});
            queueMicrotask(step);
          },
          close() {},
          error() {}
        });
      },
      () => {}
    );
  };
  step();
  return result.promise;
}

// ---- Transform streams

function transformError(stream, error) {
  controllerError(stream.readable.controller, error);
  transformErrorWritable(stream, error);
}

function transformErrorWritable(stream, error) {
  clearTransformer(stream.controller);
  const { writable } = stream;
  if (writable.state === "writable") {
    clearSink(writable.controller);
    startErroring(writable, error);
  }
  if (stream.backpressure) {
    transformPressure(stream, false);
  }
}

function clearTransformer(controller) {
  controller.transform = controller.flush = controller.cancel = undefined;
}

function transformPressure(stream, value) {
  stream.change?.resolve(undefined);
  stream.change = deferred();
  stream.backpressure = value;
}

function transformEnqueue(controller, chunk) {
  const { stream } = controller;
  const target = stream.readable.controller;
  if (!mayTake(target)) {
    throw new TypeError("The readable side is closed.");
  }
  try {
    defaultEnqueue(target, chunk);
  } catch (error) {
    transformErrorWritable(stream, error);
    throw stream.readable.error;
  }
  const pressed = target.stream.reader?.requests.length
    ? false
    : !(readableDesired(target) > 0);
  if (pressed !== stream.backpressure) {
    transformPressure(stream, true);
  }
}

function newTransform(self, { start, transform, flush, cancel }, readable, writable) {
  const stream = { kind: "transform", self };
  const controller = { kind: "transformer", stream, transform, flush, cancel };
  stream.controller = controller;
  states.set(self, stream);
  make(TransformStreamDefaultController, controller);
  const started = deferred();
  const perform = (chunk) =>
    attempt(() =>
      controller.transform
        ? controller.transform(chunk, controller.self)
        : transformEnqueue(controller, chunk)
    ).catch((error) => {
      transformError(stream, error);
      throw error;
    });
  /** Ends both sides once, whether the end comes from the reader or the writer. */
  const finish = (action, after) => {
    if (!controller.finish) {
      controller.finish = deferred();
      quiet(controller.finish.promise);
      const result = attempt(action);
      clearTransformer(controller);
      result.then(
        () => after(controller.finish),
        (error) => after(controller.finish, true, error)
      );
    }
    return controller.finish.promise;
  };
  stream.writable = newWritable(
    {
      start: () => started.promise,
      write(chunk) {
        if (!stream.backpressure) {
          return perform(chunk);
        }
        return stream.change.promise.then(() => {
          if (stream.writable.state === "erroring") {
            throw stream.writable.error;
          }
          return perform(chunk);
        });
      },
      close: () => {
        const { flush: last } = controller;
        return finish(
          () => last?.(controller.self),
          (end, isError, error) => {
            if (stream.readable.state === "errored") {
              end.reject(stream.readable.error);
            } else if (isError) {
              controllerError(stream.readable.controller, error);
              end.reject(error);
            } else {
              if (mayTake(stream.readable.controller)) {
                defaultClose(stream.readable.controller);
              }
              end.resolve(undefined);
            }
          }
        );
      },
      abort: (reason) => {
        const { cancel: last } = controller;
        return finish(
          () => last?.(reason),
          (end, isError, error) => {
            if (stream.readable.state === "errored") {
              end.reject(stream.readable.error);
            } else {
              controllerError(stream.readable.controller, isError ? error : reason);
              if (isError) {
                end.reject(error);
              } else {
                end.resolve(undefined);
              }
            }
          }
        );
      }
    },
    writable.high,
    writable.size
  );
  stream.readable = newReadable(
    {
      start: () => started.promise,
      pull() {
        transformPressure(stream, false);
        return stream.change.promise;
      },
      cancel: (reason) => {
        const { cancel: last } = controller;
        return finish(
          () => last?.(reason),
          (end, isError, error) => {
            if (stream.writable.state === "errored") {
              end.reject(stream.writable.error);
            } else {
              transformErrorWritable(stream, isError ? error : reason);
              if (isError) {
                end.reject(error);
              } else {
                end.resolve(undefined);
              }
            }
          }
        );
      }
    },
    readable.high,
    readable.size
  );
  transformPressure(stream, true);
  started.resolve(start?.(controller.self));
  return stream;
}

class TransformStream {
  constructor(transformer, writableStrategy, readableStrategy) {
    const source = dictionary(transformer, "transformer");
    const actions = {
      cancel: callback(source, "cancel"),
      flush: callback(source, "flush"),
      start: callback(source, "start"),
      transform: callback(source, "transform")
    };
    if (source.readableType !== undefined || source.writableType !== undefined) {
      throw new RangeError("The types of a transformer are reserved.");
    }
    newTransform(
      this,
      actions,
      strategyOf(readableStrategy, 0),
      strategyOf(writableStrategy, 1)
    );
  }
  get readable() {
    return own(this, "transform").readable.self;
  }
  get writable() {
    return own(this, "transform").writable.self;
  }
}

class TransformStreamDefaultController {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get desiredSize() {
    return readableDesired(own(this, "transformer").stream.readable.controller);
  }
  enqueue(chunk) {
    transformEnqueue(own(this, "transformer"), chunk);
  }
  error(reason) {
    transformError(own(this, "transformer").stream, reason);
  }
  terminate() {
    const { stream } = own(this, "transformer");
    if (mayTake(stream.readable.controller)) {
      defaultClose(stream.readable.controller);
    }
    transformErrorWritable(stream, new TypeError("The stream was terminated."));
  }
}

// ---- Queuing strategies

const countSize = { size: () => 1 }.size;
const byteSize = { size: (chunk) => chunk.byteLength }.size;

function strategyClass(kind, size) {
  return class {
    constructor(init) {
      if (Object(init) !== init || init.highWaterMark === undefined) {
        throw new TypeError("highWaterMark is needed.");
      }
      states.set(this, { kind, high: Number(init.highWaterMark) });
    }
    get highWaterMark() {
      return own(this, kind).high;
    }
    get size() {
      own(this, kind);
      return size;
    }
  };
}

const CountQueuingStrategy = strategyClass("count", countSize);
const ByteLengthQueuingStrategy = strategyClass("length", byteSize);

// ---- Text

function pair(self, actions, details) {
  const stream = newTransform({}, actions, { high: 0 }, { high: 1 });
  states.set(self, { ...details, kind: "pair", stream });
}

class TextEncoderStream {
  constructor() {
    const encoder = new TextEncoder();
    let high = "";
    pair(
      this,
      {
        transform(chunk, controller) {
          let text = high + String(chunk);
          high = "";
          const last = text.charCodeAt(text.length - 1);
          if (last >= 0xd800 && last < 0xdc00) {
            high = text.slice(-1);
            text = text.slice(0, -1);
          }
          const bytes = encoder.encode(text);
          if (bytes.length) {
            controller.enqueue(bytes);
          }
        },
        flush(controller) {
          if (high) {
            controller.enqueue(new Uint8Array([0xef, 0xbf, 0xbd]));
          }
        }
      },
      { text: "encoder" }
    );
  }
  get encoding() {
    return text(this, "encoder") && "utf-8";
  }
  get readable() {
    return text(this, "encoder").stream.readable.self;
  }
  get writable() {
    return text(this, "encoder").stream.writable.self;
  }
}

function text(object, kind) {
  const state = own(object, "pair");
  if (state.text !== kind) {
    throw new TypeError(ILLEGAL);
  }
  return state;
}

class TextDecoderStream {
  constructor(label = "utf-8", options = undefined) {
    const { fatal, ignoreBOM } = dictionary(options, "options");
    const decoder = new TextDecoder(label, {
      fatal: Boolean(fatal),
      ignoreBOM: Boolean(ignoreBOM)
    });
    const put = (controller, value) => value && controller.enqueue(value);
    pair(
      this,
      {
        transform(chunk, controller) {
          if (!(chunk instanceof ArrayBuffer) && !ArrayBuffer.isView(chunk)) {
            throw new TypeError("A chunk has to be bytes.");
          }
          put(controller, decoder.decode(chunk, { stream: true }));
        },
        flush: (controller) => put(controller, decoder.decode())
      },
      { text: "decoder", decoder }
    );
  }
  get encoding() {
    return text(this, "decoder").decoder.encoding;
  }
  get fatal() {
    return text(this, "decoder").decoder.fatal;
  }
  get ignoreBOM() {
    return text(this, "decoder").decoder.ignoreBOM;
  }
  get readable() {
    return text(this, "decoder").stream.readable.self;
  }
  get writable() {
    return text(this, "decoder").stream.writable.self;
  }
}

/** Members of a web class can be listed, unlike those of a class of a program. */
function web(classes) {
  for (const [name, Class] of Object.entries(classes)) {
    if (name.startsWith("_")) {
      continue;
    }
    Object.defineProperty(Class, "name", { value: name, configurable: true });
    for (const holder of [Class.prototype, Class]) {
      for (const [key, member] of Object.entries(
        Object.getOwnPropertyDescriptors(holder)
      )) {
        if (!["constructor", "prototype", "name", "length"].includes(key)) {
          Object.defineProperty(holder, key, { ...member, enumerable: true });
        }
      }
    }
    Object.defineProperty(Class.prototype, Symbol.toStringTag, {
      value: name,
      configurable: true
    });
  }
  return classes;
}

Object.defineProperty(ReadableStream.prototype, Symbol.asyncIterator, {
  value: ReadableStream.prototype.values,
  writable: true,
  configurable: true
});

const compressors = new WeakMap();
let host;

/** The writable and readable ends that run DATA through zlib. */
function compress(object, format, expand) {
  format = String(format);
  if (!["deflate", "deflate-raw", "gzip"].includes(format)) {
    throw new TypeError(`Unsupported compression format: '${format}'`);
  }
  const state = host("compressor", format, expand);
  const run = (chunk, last, controller) => {
    const bytes = host("compress", state, chunk, last);
    if (bytes.length) {
      controller.enqueue(bytes);
    }
  };
  compressors.set(
    object,
    new TransformStream({
      transform(chunk, controller) {
        if (!(chunk instanceof ArrayBuffer) && !ArrayBuffer.isView(chunk)) {
          throw new TypeError("The chunk is not of type BufferSource.");
        }
        run(chunk, false, controller);
      },
      flush(controller) {
        run(new Uint8Array(0), true, controller);
      }
    })
  );
}

function compressor(object, Class) {
  const stream = object instanceof Class && compressors.get(object);
  if (!stream) {
    throw new TypeError(ILLEGAL);
  }
  return stream;
}

class CompressionStream {
  constructor(format) {
    compress(this, format, false);
  }
  get readable() {
    return compressor(this, CompressionStream).readable;
  }
  get writable() {
    return compressor(this, CompressionStream).writable;
  }
}

class DecompressionStream {
  constructor(format) {
    compress(this, format, true);
  }
  get readable() {
    return compressor(this, DecompressionStream).readable;
  }
  get writable() {
    return compressor(this, DecompressionStream).writable;
  }
}

/** What the engine asks for the bodies of requests and responses. */
const bodies = {
  is: (value) => states.get(value)?.kind === "readable",
  used: (stream) => Boolean(states.get(stream).disturbed),
  tee: (stream) => stream.tee(),
  open: (bytes) =>
    new ReadableStream({
      type: "bytes",
      start(controller) {
        if (bytes.length) {
          controller.enqueue(bytes);
        }
        controller.close();
      }
    }),
  /* The stream of a body that has been read in another way. */
  read() {
    const stream = bodies.open(new Uint8Array(0));
    stream.getReader();
    states.get(stream).disturbed = true;
    return stream;
  },
  async drain(stream) {
    const reader = stream.getReader();
    const parts = [];
    let size = 0;
    for (;;) {
      const { value, done } = await reader.read();
      if (done) {
        break;
      }
      if (!(value instanceof Uint8Array)) {
        throw new TypeError("Received non-Uint8Array chunk");
      }
      parts.push(value);
      size += value.length;
    }
    const bytes = new Uint8Array(size);
    size = 0;
    for (const part of parts) {
      bytes.set(part, size);
      size += part.length;
    }
    return bytes;
  }
};

return web({
  _host: (value) => (host = value),
  _body: (action, value) => bodies[action](value),
  CompressionStream,
  DecompressionStream,
  ReadableStream,
  ReadableStreamDefaultReader,
  ReadableStreamBYOBReader,
  ReadableStreamDefaultController,
  ReadableByteStreamController,
  ReadableStreamBYOBRequest,
  WritableStream,
  WritableStreamDefaultWriter,
  WritableStreamDefaultController,
  TransformStream,
  TransformStreamDefaultController,
  CountQueuingStrategy,
  ByteLengthQueuingStrategy,
  TextEncoderStream,
  TextDecoderStream
});
