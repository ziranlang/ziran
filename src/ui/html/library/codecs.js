// The encoders and decoders of WebCodecs. The engine does the work of Opus, VP8 and VP9
// (see dom_media_codecs.h), and the plain sound formats are read here. Any other codec is
// not supported, which isConfigSupported says.
const refuse = (message) => {
  throw new TypeError(message);
};
const problem = (name, message) => new DOMException(message, name);
const wrong = (name, message) => {
  throw problem(name, message);
};
const required = (value, name) =>
  value === undefined
    ? refuse(`Failed to read the '${name}' property: Required member is undefined.`)
    : value;

// ---- Configurations

const count = (value, name) => {
  const number = Number(value);
  return Number.isFinite(number) && number >= 0 && number <= Number.MAX_SAFE_INTEGER
    ? Math.trunc(number)
    : refuse(`The ${name} is outside its range.`);
};
const real = (value, name) => {
  const number = Number(value);
  return Number.isFinite(number)
    ? number
    : refuse(`The ${name} is not a finite number.`);
};
const text = (value) => String(value);
const flag = (value) => Boolean(value);
const choice =
  (...names) =>
  (value, name) =>
    names.includes(String(value))
      ? String(value)
      : refuse(`The provided value '${value}' is not a valid ${name}.`);
const bytes = (value, name) =>
  ArrayBuffer.isView(value) ||
  value instanceof ArrayBuffer ||
  value instanceof SharedArrayBuffer
    ? value
    : refuse(`The ${name} is not a buffer.`);
const part = (rules) => (value, name) => read(value, rules, name);

/** The members of SOURCE that RULES name, converted and in the order of the standard. */
function read(source, rules, what) {
  const from = dictionary(source, what);
  const result = {};
  for (const [name, rule] of Object.entries(rules)) {
    const [change, fallback] = Array.isArray(rule) ? rule : [rule];
    const value = from[name];
    if (value !== undefined) {
      result[name] = change(value, name);
    } else if (fallback === required) {
      required(value, name);
    } else if (fallback !== undefined) {
      result[name] = fallback;
    }
  }
  return result;
}

const ACCELERATION = [
  choice("no-preference", "prefer-hardware", "prefer-software"),
  "no-preference"
];
const COLOR = part({ fullRange: flag, matrix: text, primaries: text, transfer: text });

const RULES = {
  AudioEncoder: {
    aac: part({ format: [choice("aac", "adts"), "aac"] }),
    bitrate: count,
    bitrateMode: [choice("constant", "variable"), "variable"],
    codec: [text, required],
    flac: part({ blockSize: [count, 0], compressLevel: [count, 5] }),
    numberOfChannels: [count, required],
    opus: part({
      application: [choice("audio", "lowdelay", "voip"), "audio"],
      complexity: [count, 9],
      format: [choice("opus", "ogg"), "opus"],
      frameDuration: [count, 20000],
      packetlossperc: [count, 0],
      signal: [choice("auto", "music", "voice"), "auto"],
      usedtx: [flag, false],
      useinbandfec: [flag, false]
    }),
    sampleRate: [count, required]
  },
  AudioDecoder: {
    codec: [text, required],
    description: bytes,
    numberOfChannels: [count, required],
    sampleRate: [count, required]
  },
  VideoEncoder: {
    alpha: [choice("discard", "keep"), "discard"],
    avc: part({ format: [choice("annexb", "avc"), "avc"] }),
    bitrate: count,
    bitrateMode: [choice("constant", "quantizer", "variable"), "variable"],
    codec: [text, required],
    contentHint: [text, ""],
    displayHeight: count,
    displayWidth: count,
    framerate: real,
    hardwareAcceleration: ACCELERATION,
    height: [count, required],
    latencyMode: [choice("quality", "realtime"), "quality"],
    scalabilityMode: text,
    width: [count, required]
  },
  VideoDecoder: {
    codec: [text, required],
    codedHeight: count,
    codedWidth: count,
    colorSpace: COLOR,
    description: bytes,
    displayAspectHeight: count,
    displayAspectWidth: count,
    flip: [flag, false],
    hardwareAcceleration: ACCELERATION,
    optimizeForLatency: flag,
    rotation: [real, 0]
  }
};

/** The checked form of CONFIG for the class NAME. */
function configuration(name, config) {
  const result = read(config, RULES[name], "parameter 1");
  if (!result.codec.trim()) {
    refuse("Invalid codec; codec is required.");
  }
  const positive = {
    AudioEncoder: [],
    AudioDecoder: ["numberOfChannels", "sampleRate"],
    VideoEncoder: ["width", "height", "displayWidth", "displayHeight"],
    VideoDecoder: [
      "codedWidth",
      "codedHeight",
      "displayAspectWidth",
      "displayAspectHeight"
    ]
  }[name];
  for (const key of positive) {
    if (result[key] === 0) {
      refuse(`Invalid ${key}: it has to be more than zero.`);
    }
  }
  for (const [one, other] of [
    ["codedWidth", "codedHeight"],
    ["displayWidth", "displayHeight"],
    ["displayAspectWidth", "displayAspectHeight"]
  ]) {
    if ((result[one] === undefined) !== (result[other] === undefined)) {
      refuse(`${one} and ${other} have to come together.`);
    }
  }
  return result;
}

const VP9 = /^vp09\.0[0-3]\.\d\d\.(08|10|12)(\.\d\d){0,5}$/;
const LAYERS = { L1T1: 1, L1T2: 2, L1T3: 3 };
const OPUS_RATES = [8000, 12000, 16000, 24000, 48000];
const PLAIN = /^(pcm-(u8|s16|s24|s32|f32)|ulaw|alaw)$/;
const known = {};

/** Whether this computer has the library of the codec NAME. */
function has(name, options) {
  known[name] ??= host("codec", name, options) !== undefined;
  return known[name];
}

const video = (codec) =>
  codec === "vp8"
    ? "vp8"
    : /^vp09\.00\./.test(codec) && VP9.test(codec) && codec.slice(11, 13) === "08"
      ? "vp9"
      : undefined;

const SUPPORT = {
  AudioEncoder: ({ bitrate, codec, numberOfChannels, opus = {}, sampleRate }) =>
    codec === "opus" &&
    numberOfChannels >= 1 &&
    numberOfChannels <= 2 &&
    sampleRate >= 8000 &&
    sampleRate <= 384000 &&
    (bitrate === undefined || (bitrate >= 6000 && bitrate <= 510000)) &&
    opus.format !== "ogg" &&
    [undefined, 2500, 5000, 10000, 20000, 40000, 60000].includes(opus.frameDuration) &&
    has("opus encoder", {}),
  AudioDecoder: ({ codec, numberOfChannels }) =>
    PLAIN.test(codec)
      ? numberOfChannels <= 32
      : codec === "opus" && numberOfChannels <= 2 && has("opus decoder", {}),
  VideoEncoder: ({ alpha, bitrateMode, codec, height, scalabilityMode, width }) =>
    video(codec) !== undefined &&
    alpha === "discard" &&
    bitrateMode !== "quantizer" &&
    width <= 16383 &&
    height <= 16383 &&
    (scalabilityMode === undefined || scalabilityMode in LAYERS) &&
    has("vpx encoder", { width: 16, height: 16 }),
  VideoDecoder: ({ codec }) => video(codec) !== undefined && has("vpx decoder", {})
};

// ---- The classes

const ILLEGAL_STATE = (codec, action) =>
  wrong(
    "InvalidStateError",
    `Cannot call '${action}' on ${codec.state === "closed" ? "a closed" : "an unconfigured"} codec.`
  );

/** Ends the work of STATE. ERROR is what its open promises get. */
function drop(state, error) {
  state.round++;
  state.queue = [];
  state.waiting = 0;
  state.worker = undefined;
  for (const { reject } of state.flushes.splice(0)) {
    reject(error);
  }
}

function close(state, error) {
  if (state.state === "closed") {
    return;
  }
  drop(state, error ?? problem("AbortError", "Aborted due to close()"));
  state.state = "closed";
  if (error) {
    state.error(error);
  }
}

function heard(state) {
  state.waiting--;
  if (!state.telling) {
    state.telling = true;
    task(() => {
      state.telling = false;
      dispatch(state.self, new Event("dequeue"));
    });
  }
}

/** Adds ACTION to the work of STATE, which does it after all that came before. */
function add(state, action) {
  const { round } = state;
  state.queue.push(action);
  task(() => {
    if (state.round !== round || !state.queue.length) {
      return;
    }
    const next = state.queue.shift();
    try {
      next();
    } catch (error) {
      close(state, error);
    }
  });
}

/** The members that all four classes have. WORKERS makes what does the work. */
function codec(name, action, Chunk, workers) {
  const Class = {
    [name]: class extends Hidden {
      constructor(init) {
        const { error, output } = dictionary(init, "parameter 1");
        for (const [key, value] of Object.entries({ error, output })) {
          if (typeof required(value, key) !== "function") {
            refuse(`The ${key} is not a function.`);
          }
        }
        super(SECRET);
        states.set(this, {
          kind: name,
          self: this,
          error: (value) => error.call(undefined, value),
          output: (...values) => task(() => output.apply(undefined, values)),
          flushes: [],
          queue: [],
          round: 0,
          state: "unconfigured",
          waiting: 0
        });
      }
      static isConfigSupported(config) {
        return attempt(() => {
          const checked = configuration(name, config);
          return { config: checked, supported: SUPPORT[name](checked) };
        });
      }
      get state() {
        return own(this, name).state;
      }
      configure(config) {
        const state = own(this, name);
        const checked = configuration(name, config);
        if (state.state === "closed") {
          ILLEGAL_STATE(state, "configure");
        }
        state.state = "configured";
        state.fresh = true;
        add(state, () => {
          if (!SUPPORT[name](checked)) {
            wrong("NotSupportedError", "Unsupported configuration.");
          }
          state.worker?.flush();
          state.worker = workers(checked, state);
        });
      }
      flush() {
        return attempt(() => {
          const state = own(this, name);
          if (state.state !== "configured") {
            ILLEGAL_STATE(state, "flush");
          }
          const wait = deferred();
          wait.promise.catch(() => {});
          state.flushes.push(wait);
          state.fresh = true;
          add(state, () => {
            state.worker.flush();
            const { round } = state;
            // After the outputs, which are tasks of their own.
            task(() => {
              if (state.round === round) {
                state.flushes.splice(state.flushes.indexOf(wait), 1);
                wait.resolve();
              }
            });
          });
          return wait.promise;
        });
      }
      reset() {
        const state = own(this, name);
        if (state.state === "closed") {
          ILLEGAL_STATE(state, "reset");
        }
        drop(state, problem("AbortError", "Aborted due to reset()"));
        state.state = "unconfigured";
      }
      close() {
        const state = own(this, name);
        if (state.state === "closed") {
          ILLEGAL_STATE(state, "close");
        }
        close(state);
      }
    }
  }[name];
  Object.defineProperty(Class.prototype, action + "QueueSize", {
    get() {
      return own(this, name).waiting;
    },
    configurable: true
  });
  Object.defineProperty(Class.prototype, action, {
    value: {
      [action](input, options) {
        const state = own(this, name);
        if (!(input instanceof Chunk)) {
          refuse(`parameter 1 is not of type '${Chunk.name}'.`);
        }
        if (state.state !== "configured") {
          ILLEGAL_STATE(state, action);
        }
        const work = workers.prepare(input, options, state);
        state.fresh = false;
        state.waiting++;
        add(state, () => {
          heard(state);
          work(state.worker);
        });
      }
    }[action],
    configurable: true,
    writable: true
  });
  handlers(Class, "dequeue");
  return Class;
}

const failure = (message) => problem("EncodingError", message);

/** What frame VALUE the engine answered with. It says in a text what went wrong. */
const checked = (value) => {
  if (typeof value === "string") {
    throw failure(value);
  }
  return value;
};

// ---- Sound

/** The frames of SOUND, interleaved, at RATE instead of its own. */
function resample(sound, channels, from, to) {
  if (from === to) {
    return sound;
  }
  const frames = sound.length / channels;
  const length = Math.round((frames * to) / from);
  const result = new Float32Array(length * channels);
  for (let i = 0; i < length; i++) {
    const place = Math.min((i * from) / to, frames - 1);
    const first = Math.floor(place);
    const second = Math.min(first + 1, frames - 1);
    for (let c = 0; c < channels; c++) {
      const a = sound[first * channels + c];
      result[i * channels + c] =
        a + (sound[second * channels + c] - a) * (place - first);
    }
  }
  return result;
}

const joined = (one, other) => {
  const result = new Float32Array(one.length + other.length);
  result.set(one);
  result.set(other, one.length);
  return result;
};

/** The header that a decoder of Opus gets. */
function opusHead(channels, skipped, rate) {
  const head = new Uint8Array(19);
  head.set(new TextEncoder().encode("OpusHead"));
  const view = new DataView(head.buffer);
  view.setUint8(8, 1);
  view.setUint8(9, channels);
  view.setUint16(10, skipped, true);
  view.setUint32(12, rate, true);
  return head.buffer;
}

function soundEncoder(config, state) {
  const { bitrate = -1, numberOfChannels: channels, opus = {}, sampleRate } = config;
  const rate = OPUS_RATES.includes(sampleRate) ? sampleRate : 48000;
  const size = ((opus.frameDuration ?? 20000) * rate) / 1e6;
  const engine = host("codec", "opus encoder", {
    application: { audio: 2049, lowdelay: 2051, voip: 2048 }[opus.application] ?? 2049,
    bitrate,
    complexity: opus.complexity ?? 9,
    dtx: Number(opus.usedtx ?? false),
    fec: Number(opus.useinbandfec ?? false),
    loss: opus.packetlossperc ?? 0,
    numberOfChannels: channels,
    sampleRate: rate,
    variable: Number(config.bitrateMode !== "constant")
  });
  const behind = rate * 0.0065;
  let left = new Float32Array(0);
  let start;
  let sent = 0;
  let first = true;
  const send = (sound) => {
    const data = checked(host("frame", engine, sound));
    const chunk = new EncodedAudioChunk({
      type: "key",
      timestamp: start + Math.round((sent * 1e6) / rate),
      duration: Math.round((size * 1e6) / rate),
      data
    });
    sent += size;
    const metadata = first
      ? {
          decoderConfig: {
            codec: "opus",
            description: opusHead(channels, behind, sampleRate),
            numberOfChannels: channels,
            sampleRate: rate
          }
        }
      : {};
    first = false;
    state.output(chunk, metadata);
  };
  return {
    encode({ channels: given, from, sound, timestamp }) {
      if (given !== channels) {
        throw failure("The number of channels differs from the configuration.");
      }
      start ??= timestamp;
      left = joined(left, resample(sound, channels, from, rate));
      let at = 0;
      for (; at + size * channels <= left.length; at += size * channels) {
        send(left.slice(at, at + size * channels));
      }
      left = left.slice(at);
    },
    /** The encoder is some sound behind, which the silence at the end brings out. */
    flush() {
      if (start !== undefined) {
        let at = 0;
        for (; at < left.length + behind * channels; at += size * channels) {
          const last = new Float32Array(size * channels);
          last.set(left.subarray(at, at + size * channels));
          send(last);
        }
      }
      left = new Float32Array(0);
      start = undefined;
      sent = 0;
    }
  };
}
soundEncoder.prepare = (data) => {
  const {
    format,
    numberOfChannels: channels,
    numberOfFrames,
    sampleRate,
    timestamp
  } = data;
  if (format === null) {
    refuse("The AudioData is closed.");
  }
  const sound = new Float32Array(channels * numberOfFrames);
  const plane = new Float32Array(numberOfFrames);
  for (let c = 0; c < channels; c++) {
    data.copyTo(plane, { planeIndex: c, format: "f32-planar" });
    plane.forEach((sample, i) => (sound[i * channels + c] = sample));
  }
  return (worker) => worker.encode({ channels, from: sampleRate, sound, timestamp });
};

/** The value of BYTE in the two formats of telephones. */
const telephone = {
  ulaw(byte) {
    const value = ~byte & 255;
    const size = ((((value & 15) << 3) + 132) << ((value >> 4) & 7)) - 132;
    return (value & 128 ? -size : size) / 32768;
  },
  alaw(byte) {
    const value = byte ^ 85;
    const step = (value >> 4) & 7;
    const low = (value & 15) << 4;
    const size = step ? (low + 264) << (step - 1) : low + 8;
    return (value & 128 ? size : -size) / 32768;
  }
};

function plainSound(codec, chunk) {
  const data = new DataView(chunk.buffer);
  const width = { u8: 1, s16: 2, s24: 3, s32: 4, f32: 4 }[codec.slice(4)] ?? 1;
  return Float32Array.from({ length: Math.floor(chunk.length / width) }, (_, i) => {
    const at = i * width;
    switch (codec) {
      case "pcm-u8":
        return (data.getUint8(at) - 128) / 128;
      case "pcm-s16":
        return data.getInt16(at, true) / 32768;
      case "pcm-s24":
        return (data.getInt16(at + 1, true) * 256 + data.getUint8(at)) / 8388608;
      case "pcm-s32":
        return data.getInt32(at, true) / 2147483648;
      case "pcm-f32":
        return data.getFloat32(at, true);
      default:
        return telephone[codec](data.getUint8(at));
    }
  });
}

function soundDecoder(config, state) {
  const { codec, description, numberOfChannels, sampleRate } = config;
  const plain = codec !== "opus";
  const engine = plain
    ? undefined
    : host("codec", "opus decoder", { numberOfChannels });
  const rate = plain ? sampleRate : 48000;
  let skip = 0;
  if (!plain && description !== undefined) {
    const head = ArrayBuffer.isView(description)
      ? new Uint8Array(
          description.buffer,
          description.byteOffset,
          description.byteLength
        )
      : new Uint8Array(description);
    skip = head.length >= 12 ? head[10] + head[11] * 256 : 0;
  }
  let start;
  let heardFrames = 0;
  return {
    decode({ data, timestamp }) {
      start ??= timestamp;
      const sound = plain
        ? plainSound(codec, data)
        : checked(host("frame", engine, data));
      const dropped = Math.min(skip, sound.length / numberOfChannels);
      skip -= dropped;
      const kept = sound.subarray(dropped * numberOfChannels);
      const frames = Math.floor(kept.length / numberOfChannels);
      if (frames) {
        state.output(
          new AudioData({
            format: "f32",
            sampleRate: rate,
            numberOfFrames: frames,
            numberOfChannels,
            timestamp: start + Math.round((heardFrames * 1e6) / rate),
            data: kept
          })
        );
      }
      heardFrames += frames;
    },
    flush() {
      start = undefined;
      heardFrames = 0;
    }
  };
}

/** Reads CHUNK for a decoder. The first one after a start has to be a key frame. */
const compressed = (chunk, _, state) => {
  if (state.fresh && chunk.type !== "key") {
    wrong("DataError", "A key frame is required after configure() or flush().");
  }
  const { duration, timestamp } = chunk;
  const data = new Uint8Array(chunk.byteLength);
  chunk.copyTo(data);
  return (worker) => worker.decode({ data, duration, timestamp });
};
soundDecoder.prepare = compressed;

// ---- Pictures

const SRGB = {
  fullRange: true,
  matrix: "bt709",
  primaries: "bt709",
  transfer: "iec61966-2-1"
};

// What a frame does with the three pictures that later ones are made from: the last one,
// the golden one and the spare one. The numbers are the flags of libvpx.
const KEY = 1;
const NO_LAST = 1 << 18;
const NO_GOLDEN = 1 << 22;
const NO_SPARE = 1 << 23;
const WITHOUT_GOLDEN = 1 << 17;
const WITHOUT_SPARE = 1 << 21;
const PATTERNS = {
  2: [
    [0, NO_GOLDEN | NO_SPARE | WITHOUT_GOLDEN | WITHOUT_SPARE],
    [1, NO_LAST | NO_GOLDEN | NO_SPARE | WITHOUT_GOLDEN | WITHOUT_SPARE]
  ],
  3: [
    [0, NO_GOLDEN | NO_SPARE | WITHOUT_GOLDEN | WITHOUT_SPARE],
    [2, NO_LAST | NO_GOLDEN | NO_SPARE | WITHOUT_GOLDEN | WITHOUT_SPARE],
    [1, NO_LAST | NO_SPARE | WITHOUT_GOLDEN | WITHOUT_SPARE],
    [2, NO_LAST | NO_GOLDEN | NO_SPARE | WITHOUT_SPARE]
  ]
};

function pictureEncoder(config, state) {
  const { codec, framerate = 30, height, scalabilityMode, width } = config;
  const engine = host("codec", "vpx encoder", {
    bitrate: config.bitrate ?? Math.max(100000, width * height * framerate * 0.1),
    constant: config.bitrateMode === "constant",
    height,
    vp9: video(codec) === "vp9",
    width
  });
  const pattern = PATTERNS[LAYERS[scalabilityMode]];
  let since = 0;
  let first = true;
  return {
    encode({ duration, keyFrame, pixels, timestamp }) {
      const wanted = first || keyFrame;
      since = wanted ? 0 : since;
      const [layer, flags] = pattern?.[since++ % pattern.length] ?? [0, 0];
      const [data, key] = checked(
        host(
          "frame",
          engine,
          pixels(width, height),
          duration ?? 1e6 / framerate,
          wanted ? KEY : flags,
          SRGB
        )
      );
      const metadata = {};
      if (first) {
        metadata.decoderConfig = {
          codec,
          codedHeight: height,
          codedWidth: width,
          colorSpace: { ...SRGB },
          flip: false,
          hardwareAcceleration: "no-preference",
          rotation: 0
        };
      }
      if (pattern) {
        metadata.svc = { temporalLayerId: layer };
      }
      first = false;
      const chunk = { type: key ? "key" : "delta", timestamp, data };
      if (duration !== null) {
        chunk.duration = duration;
      }
      state.output(new EncodedVideoChunk(chunk), metadata);
    },
    flush() {}
  };
}
pictureEncoder.prepare = (frame, options) => {
  const { keyFrame = false } = dictionary(options, "parameter 2");
  const { duration, format, timestamp } = frame;
  if (format === null) {
    refuse("Cannot encode a closed frame.");
  }
  const copy = frame.clone();
  const pixels = (width, height) => {
    const result = host("pixels", copy, width, height);
    copy.close();
    return result;
  };
  return (worker) =>
    worker.encode({ duration, keyFrame: Boolean(keyFrame), pixels, timestamp });
};

function pictureDecoder(config, state) {
  const { codec, colorSpace = {}, displayAspectHeight, displayAspectWidth } = config;
  const engine = host("codec", "vpx decoder", { vp9: video(codec) === "vp9" });
  return {
    decode({ data, duration, timestamp }) {
      const picture = checked(host("frame", engine, data, colorSpace));
      if (!picture) {
        return;
      }
      const [width, height, pixels] = picture;
      const init = {
        format: "RGBX",
        codedWidth: width,
        codedHeight: height,
        timestamp
      };
      if (duration !== null) {
        init.duration = duration;
      }
      if (displayAspectWidth) {
        init.displayWidth = Math.round(
          (height * displayAspectWidth) / displayAspectHeight
        );
        init.displayHeight = height;
      }
      state.output(new VideoFrame(pixels, init));
    },
    flush() {}
  };
}
pictureDecoder.prepare = compressed;

return web({
  AudioDecoder: codec("AudioDecoder", "decode", EncodedAudioChunk, soundDecoder),
  AudioEncoder: codec("AudioEncoder", "encode", AudioData, soundEncoder),
  VideoDecoder: codec("VideoDecoder", "decode", EncodedVideoChunk, pictureDecoder),
  VideoEncoder: codec("VideoEncoder", "encode", VideoFrame, pictureEncoder)
});
