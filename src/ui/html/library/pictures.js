// ImageDecoder. The engine decodes single pictures (see dom_picture.h). This reads how GIF,
// WebP and PNG files hold several of them, and puts each one on top of those before it.
const refuse = (message) => {
  throw new TypeError(message);
};
const problem = (name, message) => new DOMException(message, name);
const TYPES = [
  "image/avif",
  "image/bmp",
  "image/gif",
  "image/jpeg",
  "image/jpg",
  "image/png",
  "image/webp"
];
const COLORS = {
  fullRange: true,
  matrix: "rgb",
  primaries: "bt709",
  transfer: "iec61966-2-1"
};

const joined = (...parts) => {
  const result = new Uint8Array(parts.reduce((size, part) => size + part.length, 0));
  let at = 0;
  for (const part of parts) {
    result.set(part, at);
    at += part.length;
  }
  return result;
};
const text = (bytes, at, length) =>
  String.fromCharCode(...bytes.subarray(at, at + length));
const little = (bytes, at, size) => {
  let value = 0;
  for (let i = size - 1; i >= 0; i--) {
    value = value * 256 + (bytes[at + i] ?? 0);
  }
  return value;
};
const big = (bytes, at, size) => {
  let value = 0;
  for (let i = 0; i < size; i++) {
    value = value * 256 + (bytes[at + i] ?? 0);
  }
  return value;
};

// ---- The pictures of a file. Each reader returns what is there so far: frames with the
// file of a single picture, and how often they repeat. A frame that has no place covers all.

const KEEP = 0;
const CLEAR = 1;
const RESTORE = 2;

function gif(bytes) {
  const table = (flags) => (flags & 128 ? 3 * 2 ** ((flags & 7) + 1) : 0);
  const start = 13 + table(bytes[10]);
  const result = { frames: [], loops: undefined };
  if (!text(bytes, 0, 6).startsWith("GIF8") || bytes.length < start) {
    return undefined;
  }
  const blocks = (at) => {
    while (bytes[at]) {
      at += bytes[at] + 1;
    }
    return at < bytes.length ? at + 1 : undefined;
  };
  let control;
  let at = start;
  while (at < bytes.length && bytes[at] !== 0x3b) {
    const from = at;
    if (bytes[at] === 0x21) {
      at = blocks(at + 2);
      if (at === undefined) {
        break;
      }
      if (bytes[from + 1] === 0xf9) {
        control = bytes.slice(from, at);
      } else if (
        text(bytes, from + 3, 11) === "NETSCAPE2.0" &&
        bytes[from + 15] === 1
      ) {
        result.loops = little(bytes, from + 16, 2) || Infinity;
      }
    } else if (bytes[at] === 0x2c) {
      at = blocks(at + 11 + table(bytes[at + 9]));
      if (at === undefined) {
        break;
      }
      const flags = control?.[3] ?? 0;
      const delay = control ? little(control, 4, 2) * 10 : 0;
      const dispose = (flags >> 2) & 7;
      if (control) {
        control[3] = flags & 1; // The engine shows one picture, which nothing follows.
      }
      result.frames.push({
        blend: true,
        dispose: dispose === 2 ? CLEAR : dispose === 3 ? RESTORE : KEEP,
        // Browsers show a picture that asks for less than this for longer.
        duration: delay * 1000,
        file: joined(
          bytes.subarray(0, start),
          control ?? [],
          bytes.subarray(from, at),
          [0x3b]
        ),
        place: [1, 3, 5, 7].map((i) => little(bytes, from + i, 2)),
        whole: true
      });
      control = undefined;
    } else {
      break;
    }
  }
  result.animated = true;
  result.loops ??= result.frames.length > 1 ? 0 : Infinity;
  result.width = little(bytes, 6, 2);
  result.height = little(bytes, 8, 2);
  return result;
}

function webp(bytes) {
  if (text(bytes, 0, 4) !== "RIFF" || text(bytes, 8, 4) !== "WEBP") {
    return undefined;
  }
  const chunk = (name, data) => {
    const size = data.length;
    const head = [size, size >> 8, size >> 16, size >> 24].map((part) => part & 255);
    return joined(new TextEncoder().encode(name), head, data, size % 2 ? [0] : []);
  };
  const result = { frames: [], loops: 0, width: 0, height: 0 };
  let still = true;
  for (let at = 12; at + 8 <= bytes.length;) {
    const name = text(bytes, at, 4);
    const size = little(bytes, at + 4, 4);
    const from = at + 8;
    if (from + size > bytes.length) {
      break;
    }
    if (name === "VP8X") {
      still = !(bytes[from] & 2);
      result.width = little(bytes, from + 4, 3) + 1;
      result.height = little(bytes, from + 7, 3) + 1;
    } else if (name === "ANIM") {
      result.loops = little(bytes, from + 4, 2) || Infinity;
    } else if (name === "ANMF") {
      const [x, y, w, h] = [0, 3, 6, 9].map((i) => little(bytes, from + i, 3));
      const flags = bytes[from + 15];
      const data = bytes.subarray(from + 16, from + size);
      const head = new Uint8Array(10);
      head[0] = text(data, 0, 4) === "ALPH" ? 16 : 0;
      head.set(bytes.subarray(from + 6, from + 12), 4);
      const body = joined(
        new TextEncoder().encode("WEBP"),
        head[0] ? chunk("VP8X", head) : [],
        data
      );
      result.frames.push({
        blend: !(flags & 2),
        dispose: flags & 1 ? CLEAR : KEEP,
        duration: little(bytes, from + 12, 3) * 1000,
        file: chunk("RIFF", body),
        place: [x * 2, y * 2, w + 1, h + 1]
      });
    }
    at = from + size + (size % 2);
  }
  return still ? undefined : { ...result, animated: true };
}

const sums = Array.from({ length: 256 }, (_, i) => {
  let value = i;
  for (let bit = 0; bit < 8; bit++) {
    value = value & 1 ? 0xedb88320 ^ (value >>> 1) : value >>> 1;
  }
  return value;
});

function png(bytes) {
  const long = (value) =>
    [value >>> 24, value >>> 16, value >>> 8, value].map((v) => v & 255);
  const chunk = (name, data) => {
    const body = joined(new TextEncoder().encode(name), data);
    let sum = -1;
    for (const byte of body) {
      sum = sums[(sum ^ byte) & 255] ^ (sum >>> 8);
    }
    return joined(long(data.length), body, long(~sum));
  };
  const result = { frames: [], loops: 0, width: 0, height: 0 };
  const shared = [];
  let header;
  let animated = false;
  let frame;
  const finish = () => {
    if (frame?.data.length) {
      const size = joined(header);
      size.set(long(frame.place[2]), 0);
      size.set(long(frame.place[3]), 4);
      frame.file = joined(
        bytes.subarray(0, 8),
        chunk("IHDR", size),
        ...shared,
        chunk("IDAT", joined(...frame.data)),
        chunk("IEND", [])
      );
      result.frames.push(frame);
    }
    frame = undefined;
  };
  for (let at = 8; at + 12 <= bytes.length;) {
    const size = big(bytes, at, 4);
    const name = text(bytes, at + 4, 4);
    const data = bytes.subarray(at + 8, at + 8 + size);
    const next = at + 12 + size;
    if (next > bytes.length) {
      break;
    }
    if (name === "IHDR") {
      header = data;
      result.width = big(data, 0, 4);
      result.height = big(data, 4, 4);
    } else if (name === "acTL") {
      animated = true;
      result.loops = big(data, 4, 4) || Infinity;
    } else if (name === "fcTL") {
      finish();
      const place = [12, 16, 4, 8].map((i) => big(data, i, 4));
      frame = {
        blend: data[25] === 1,
        data: [],
        dispose: data[24] === 1 ? CLEAR : data[24] === 2 ? RESTORE : KEEP,
        duration: Math.round((big(data, 20, 2) * 1e6) / (big(data, 22, 2) || 100)),
        place
      };
    } else if (name === "IDAT") {
      frame?.data.push(data);
    } else if (name === "fdAT") {
      frame?.data.push(data.subarray(4));
    } else if (name === "IEND") {
      finish();
    } else if (!frame && !result.frames.length) {
      shared.push(bytes.subarray(at, next));
    }
    at = next;
  }
  return animated ? { ...result, animated: true } : undefined;
}

/** The pictures of a file, which is COMPLETE or still comes in. */
function pictures(type, bytes, complete) {
  const found = { "image/gif": gif, "image/webp": webp, "image/png": png }[type]?.(
    bytes
  );
  if (found || !complete || type === "image/gif") {
    return found?.frames.length ? found : undefined;
  }
  const single = host("picture", type, bytes);
  return (
    single && {
      animated: false,
      frames: [{ single }],
      height: single[1],
      loops: 0,
      width: single[0]
    }
  );
}

/** The engine's pixels of the frame INDEX in STATE, over those of the frames before it. */
function compose(state, index) {
  const { frames, height, width } = state.found;
  if (frames[index].single) {
    return frames[index].single[2];
  }
  let shown = state.shown;
  if (!shown || shown.index > index) {
    shown = state.shown = { index: -1, pixels: new Uint8Array(width * height * 4) };
  }
  while (shown.index < index) {
    const before = frames[shown.index];
    if (before?.dispose === CLEAR) {
      const [x, y, w, h] = before.place;
      for (let row = y; row < Math.min(height, y + h); row++) {
        shown.pixels.fill(
          0,
          (row * width + x) * 4,
          (row * width + Math.min(width, x + w)) * 4
        );
      }
    } else if (before?.dispose === RESTORE) {
      shown.pixels = shown.saved;
    }
    shown.index++;
    const { blend, dispose, file, place, whole } = frames[shown.index];
    shown.saved = dispose === RESTORE ? shown.pixels.slice() : undefined;
    const picture = host("picture", state.type, file);
    if (!picture) {
      throw problem("EncodingError", "Failed to decode frame.");
    }
    host("compose", shown.pixels, width, picture, place, blend, Boolean(whole));
  }
  return shown.pixels.slice();
}

// ---- The classes

class ImageTrack {
  constructor() {
    refuse("Failed to construct 'ImageTrack': Illegal constructor");
  }
  get animated() {
    return own(this, "picture track").owner.found.animated;
  }
  get frameCount() {
    return own(this, "picture track").owner.found.frames.length;
  }
  get repetitionCount() {
    return own(this, "picture track").owner.found.loops;
  }
  get selected() {
    return own(this, "picture track").selected;
  }
  set selected(value) {
    const track = own(this, "picture track");
    if (track.selected && !value) {
      stop(track.owner, "Aborted by track change.");
    }
    track.selected = Boolean(value);
  }
}

class ImageTrackList {
  constructor() {
    refuse("Failed to construct 'ImageTrackList': Illegal constructor");
  }
  get length() {
    return own(this, "picture tracks").tracks.length;
  }
  get ready() {
    return own(this, "picture tracks").ready.promise;
  }
  get selectedIndex() {
    return own(this, "picture tracks").tracks.findIndex(({ selected }) => selected);
  }
  get selectedTrack() {
    return own(this, "picture tracks").tracks.find(({ selected }) => selected) ?? null;
  }
}
Object.defineProperty(ImageTrackList.prototype, Symbol.iterator, {
  value: Array.prototype[Symbol.iterator],
  configurable: true,
  writable: true
});

/** Ends the open decodes of STATE. */
function stop(state, message) {
  for (const { reject } of state.waiting.splice(0)) {
    reject(problem("AbortError", message));
  }
}

function clear(state) {
  const list = own(state.tracks, "picture tracks");
  if (list.tracks.length) {
    delete state.tracks[0];
    list.tracks = [];
  }
}

/** STATE cannot read its data. */
function broken(state, message) {
  state.error = problem("InvalidStateError", "The decoder has been closed.");
  own(state.tracks, "picture tracks").ready.reject(
    problem("InvalidStateError", message)
  );
  stop(state, "Aborted by failure.");
  clear(state);
}

/** More of the data came in, or all of it. */
function grown(state) {
  if (state.error) {
    return;
  }
  const list = own(state.tracks, "picture tracks");
  const found = pictures(state.type, state.bytes, state.complete);
  if (found) {
    state.found = found;
    if (!list.tracks.length) {
      const track = make(ImageTrack, {
        kind: "picture track",
        owner: state,
        selected: true
      });
      list.tracks = [track];
      Object.defineProperty(state.tracks, 0, {
        value: track,
        configurable: true,
        enumerable: true
      });
      list.ready.resolve();
    }
  } else if (state.complete) {
    broken(state, "Failed to retrieve track metadata.");
  }
  answer(state);
}

/** Does the decodes whose pictures are there. */
function answer(state) {
  for (const job of state.waiting.slice()) {
    const { index, reject, resolve } = job;
    const count = state.found?.frames.length ?? 0;
    if (index >= count && !state.complete) {
      continue;
    }
    state.waiting.splice(state.waiting.indexOf(job), 1);
    if (index >= count) {
      reject(
        new RangeError(
          `The frame index provided (${index}) is outside the range [0, ${count}).`
        )
      );
      continue;
    }
    try {
      const { frames, height, width } = state.found;
      const pixels = compose(state, index);
      const timestamp = frames
        .slice(0, index)
        .reduce((sum, { duration }) => sum + duration, 0);
      const init = {
        codedHeight: height,
        codedWidth: width,
        colorSpace: COLORS,
        format: host("opaque pixels", pixels) ? "BGRX" : "BGRA",
        timestamp
      };
      if (frames[index].duration !== undefined) {
        init.duration = frames[index].duration;
      }
      resolve({ image: new VideoFrame(pixels, init), complete: true });
    } catch (error) {
      reject(error);
    }
  }
}

async function follow(state, stream) {
  const reader = stream.getReader();
  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (state.error) {
        reader.cancel().catch(() => {});
        return;
      }
      if (done) {
        break;
      }
      if (!ArrayBuffer.isView(value) && !(value instanceof ArrayBuffer)) {
        throw new TypeError("The chunk is not a buffer.");
      }
      state.bytes = joined(state.bytes, view(value));
      grown(state);
    }
  } catch {
    broken(state, "Failed to retrieve track metadata.");
  }
  state.complete = true;
  grown(state);
  state.completed.resolve();
}

const view = (data) =>
  ArrayBuffer.isView(data)
    ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
    : new Uint8Array(data);

class ImageDecoder {
  constructor(init) {
    const failed = "Failed to construct 'ImageDecoder': ";
    if (!arguments.length) {
      refuse(`${failed}1 argument required, but only 0 present.`);
    }
    const given = dictionary(init, "parameter 1");
    const conversion = given.colorSpaceConversion;
    if (conversion !== undefined && !["default", "none"].includes(String(conversion))) {
      refuse(
        `${failed}Failed to read the 'colorSpaceConversion' property from 'ImageDecoderInit': The provided value '${conversion}' is not a valid enum value of type ColorSpaceConversion.`
      );
    }
    const { data } = given;
    const required = (name, message) =>
      refuse(
        `${failed}Failed to read the '${name}' property from 'ImageDecoderInit': ${message}`
      );
    if (data === undefined) {
      required("data", "Required member is undefined.");
    }
    const stream = data instanceof ReadableStream;
    if (
      !stream &&
      !ArrayBuffer.isView(data) &&
      !(data instanceof ArrayBuffer) &&
      !(data instanceof SharedArrayBuffer)
    ) {
      required(
        "data",
        "The provided value is not of type '(ReadableStream or [AllowShared] ArrayBuffer or [AllowShared] ArrayBufferView)'."
      );
    }
    for (const name of ["desiredHeight", "desiredWidth"]) {
      if (given[name] !== undefined && !(Number(given[name]) >= 0)) {
        required(name, "The value is outside its range.");
      }
    }
    const transfer = Array.from(given.transfer ?? []);
    if (given.type === undefined) {
      required("type", "Required member is undefined.");
    }
    const type = String(given.type).toLowerCase();
    if (!stream && !data.byteLength) {
      refuse(`${failed}No image data provided`);
    }
    const state = {
      kind: "picture decoder",
      bytes: stream ? new Uint8Array(0) : view(data).slice(),
      complete: !stream,
      completed: deferred(),
      tracks: make(ImageTrackList, {
        kind: "picture tracks",
        ready: deferred(),
        tracks: []
      }),
      type,
      waiting: []
    };
    if (transfer.length) {
      structuredClone(null, { transfer });
    }
    state.self = this;
    states.set(this, state);
    quiet(state.completed.promise);
    quiet(own(state.tracks, "picture tracks").ready.promise);
    if (!TYPES.includes(type) || !host("picture", type)) {
      state.complete = false;
      state.error = problem(
        "NotSupportedError",
        `The provided image type (${type}) is not supported`
      );
      own(state.tracks, "picture tracks").ready.reject(state.error);
      state.completed.reject(state.error);
    } else if (stream) {
      follow(state, data);
    } else {
      state.completed.resolve();
      task(() => grown(state));
    }
  }
  static isTypeSupported(type) {
    return attempt(() => {
      if (!arguments.length) {
        refuse("1 argument required, but only 0 present.");
      }
      const name = String(type).toLowerCase();
      return TYPES.includes(name) && host("picture", name);
    });
  }
  get type() {
    return own(this, "picture decoder").type;
  }
  get complete() {
    return own(this, "picture decoder").complete;
  }
  get completed() {
    return own(this, "picture decoder").completed.promise;
  }
  get tracks() {
    return own(this, "picture decoder").tracks;
  }
  decode(options) {
    return attempt(() => {
      const state = own(this, "picture decoder");
      const { completeFramesOnly = true, frameIndex = 0 } = dictionary(
        options,
        "parameter 1"
      );
      Boolean(completeFramesOnly);
      const index = Number(frameIndex);
      if (!(index >= 0 && index < 2 ** 32)) {
        refuse("The frameIndex is outside its range.");
      }
      if (state.error) {
        throw state.error;
      }
      const wait = { ...deferred(), index: Math.trunc(index) };
      const list = own(state.tracks, "picture tracks");
      const fail = (error) => {
        state.waiting = state.waiting.filter((one) => one !== wait);
        wait.reject(error);
      };
      state.waiting.push(wait);
      list.ready.promise.then(
        () => {
          if (list.tracks.some(({ selected }) => selected)) {
            task(() => answer(state));
          } else {
            fail(problem("InvalidStateError", "No selected track."));
          }
        },
        () => fail(state.error)
      );
      return wait.promise;
    });
  }
  reset() {
    stop(own(this, "picture decoder"), "Aborted by reset.");
  }
  close() {
    const state = own(this, "picture decoder");
    if (state.error) {
      return;
    }
    state.error = problem("InvalidStateError", "The decoder has been closed.");
    stop(state, "Aborted by failure.");
    clear(state);
    state.type = "";
    state.bytes = state.found = state.shown = undefined;
    const { ready } = own(state.tracks, "picture tracks");
    ready.reject(problem("AbortError", "Aborted by close."));
    if (!state.complete) {
      state.completed.reject(problem("AbortError", "Aborted by close."));
    }
  }
}

return web({
  ImageDecoder,
  ImageTrack,
  ImageTrackList
});
