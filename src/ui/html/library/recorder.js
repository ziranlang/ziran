// MediaRecorder. It writes WebM files with VP8 or VP9 pictures and Opus sound. The engine
// encodes them (dom_media_codecs.h) and gives what a track holds at the moment.
const { clearTimeout, performance, setTimeout } = globalThis;
const RATE = 48000;
const PACKET = 960; // 20 ms of sound
const DELAY = 312; // samples that the encoder of Opus is behind
const CLUSTER_MS = 5000;
const KEY_FRAME = 1;
const SRGB = {
  fullRange: true,
  matrix: "bt709",
  primaries: "bt709",
  transfer: "iec61966-2-1"
};
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};

// ---- Types

const known = {};
const has = (name, options) =>
  (known[name] ??= host("codec", name, options) !== undefined);
const ENGINES = {
  opus: () => has("opus encoder", {}),
  vp8: () => has("vpx encoder", { width: 16, height: 16 }),
  vp9: () => has("vpx encoder", { width: 16, height: 16 })
};

/** The kind and the codecs that TYPE names, or undefined if they cannot be written. */
function readType(type) {
  if (type === "") {
    return { codecs: [], kind: "" };
  }
  const [, kind, , quoted, plain = ""] =
    /^\s*(audio|video)\/webm\s*(?:;\s*codecs\s*=\s*("([^"]*)"|([^;\s]*))\s*)?$/i.exec(
      type
    ) ?? [];
  if (!kind) {
    return undefined;
  }
  const codecs = (quoted ?? plain)
    .toLowerCase()
    .split(",")
    .map((name) => name.trim())
    .filter(Boolean);
  const audio = kind.toLowerCase() === "audio";
  return codecs.every((name) => (!audio || name === "opus") && ENGINES[name]?.())
    ? { codecs, kind: kind.toLowerCase() }
    : undefined;
}

// ---- The container

const ascii = (text) => new TextEncoder().encode(text);
function joined(list) {
  const result = new Uint8Array(list.reduce((size, { length }) => size + length, 0));
  let at = 0;
  for (const part of list) {
    result.set(part, at);
    at += part.length;
  }
  return result;
}
const digits = (value) => {
  const result = [];
  do {
    result.unshift(value % 256);
    value = Math.floor(value / 256);
  } while (value);
  return result;
};
const real = (value) => {
  const data = new DataView(new ArrayBuffer(8));
  data.setFloat64(0, value);
  return new Uint8Array(data.buffer);
};
const UNKNOWN = [1, 255, 255, 255, 255, 255, 255, 255];

function element(id, ...body) {
  const data = joined(body);
  const size = digits(data.length);
  while (size.length < 4) {
    size.unshift(0);
  }
  size[0] |= 16;
  return joined([digits(id), size, data]);
}

function header(tracks) {
  const entry = ({ codec, height, id, kind, width }) =>
    kind === "video"
      ? element(
          0xae,
          element(0xd7, [id]),
          element(0x73c5, [id]),
          element(0x83, [1]),
          element(0x86, ascii(codec === "vp9" ? "V_VP9" : "V_VP8")),
          element(0xe0, element(0xb0, digits(width)), element(0xba, digits(height)))
        )
      : element(
          0xae,
          element(0xd7, [id]),
          element(0x73c5, [id]),
          element(0x83, [2]),
          element(0x86, ascii("A_OPUS")),
          element(0x63a2, ascii("OpusHead"), [
            ...[1, 2, DELAY & 255, DELAY >> 8, 0x80, 0xbb, 0, 0, 0, 0, 0]
          ]),
          element(0x56aa, digits(6500000)),
          element(0x56bb, digits(80000000)),
          element(0xe1, element(0xb5, real(RATE)), element(0x9f, [2]))
        );
  return joined([
    element(
      0x1a45dfa3,
      element(0x4286, [1]),
      element(0x42f7, [1]),
      element(0x42f2, [4]),
      element(0x42f3, [8]),
      element(0x4282, ascii("webm")),
      element(0x4287, [4]),
      element(0x4285, [2])
    ),
    digits(0x18538067),
    UNKNOWN,
    element(
      0x1549a966,
      element(0x2ad7b1, digits(1000000)),
      element(0x4d80, ascii("Ziran")),
      element(0x5741, ascii("Ziran"))
    ),
    element(0x1654ae6b, ...tracks.map(entry))
  ]);
}

/** Adds an encoded frame of TRACK at TIME, in milliseconds, to what STATE has written. */
function write(state, track, time, key, data) {
  time = Math.max(0, Math.round(time));
  if (
    state.cluster === undefined ||
    time - state.cluster > CLUSTER_MS ||
    time < state.cluster - 30000
  ) {
    state.cluster = time;
    state.data.push(joined([digits(0x1f43b675), UNKNOWN, element(0xe7, digits(time))]));
  }
  const offset = (time - state.cluster) & 0xffff;
  state.data.push(
    element(0xa3, [128 | track.id, offset >> 8, offset & 255, key ? 128 : 0], data)
  );
}

// ---- The work

const elapsed = (state) =>
  state.before + (state.state === "recording" ? performance.now() - state.since : 0);

const encoded = (value) => {
  if (typeof value === "string") {
    wrong("EncodingError", value);
  }
  return value;
};

function takePicture(state, track, last) {
  const frame = host("track frame", track.source, !track.started);
  if (!frame && !last) {
    return;
  }
  const time = elapsed(state);
  if (frame) {
    const { height, width } = track;
    const wanted = !track.started || time - track.key >= CLUSTER_MS;
    const [data, key] = encoded(
      host(
        "frame",
        track.engine,
        host("pixels", frame, width, height),
        Math.max(1, time - (track.time ?? time - 40)) * 1000,
        wanted ? KEY_FRAME : 0,
        SRGB
      )
    );
    track.started = true;
    track.time = time;
    if (key) {
      track.key = time;
    }
    write(state, track, time, key, data);
  }
}

function takeSound(state, track, last) {
  const [place, data] = host("track sound", track.source, track.place, RATE);
  track.place = place;
  const wanted = Math.floor((elapsed(state) * RATE) / 1000);
  let have = track.left.length / 2 + data.length / 2;
  const missing = wanted - (track.packets * PACKET + have);
  // Where nothing plays there is silence.
  const silence = new Float32Array(
    missing > RATE / 5 || last ? Math.max(0, missing) * 2 : 0
  );
  const all = new Float32Array(have * 2 + silence.length + (last ? PACKET * 2 : 0));
  all.set(track.left);
  all.set(data, track.left.length + silence.length);
  have = all.length / 2;
  let at = 0;
  for (; at + PACKET <= have; at += PACKET) {
    const packet = encoded(
      host("frame", track.engine, all.slice(at * 2, (at + PACKET) * 2))
    );
    write(state, track, track.packets++ * 20, true, packet);
  }
  track.left = all.slice(at * 2);
}

function take(state, last = false) {
  for (const track of state.tracks) {
    (track.kind === "video" ? takePicture : takeSound)(state, track, last);
  }
}

function tick(state) {
  const { round } = state;
  state.timer = setTimeout(() => {
    if (state.round !== round || state.state === "inactive") {
      return;
    }
    if (state.state === "recording") {
      try {
        take(state);
      } catch (error) {
        const event = new ErrorEvent("error", { error, message: error.message });
        task(() => dispatch(state.self, event));
        end(state);
        return;
      }
      if (state.slice !== undefined && elapsed(state) - state.sent >= state.slice) {
        state.sent = elapsed(state);
        give(state);
      }
    }
    if (state.stream.getTracks().every(({ readyState }) => readyState === "ended")) {
      end(state);
    } else {
      tick(state);
    }
  }, state.step);
}

/** Sends what is written so far. */
function give(state) {
  const data = new Blob(state.data, { type: state.type });
  const now = performance.now();
  state.first ??= now;
  const timecode = now - state.first;
  state.data = [];
  task(() => dispatch(state.self, new BlobEvent("dataavailable", { data, timecode })));
}

const say = (state, type) => task(() => dispatch(state.self, new Event(type)));

function end(state) {
  try {
    take(state, true);
  } catch {
    // What was written up to here is a whole file.
  }
  state.before = elapsed(state);
  state.state = "inactive";
  state.round++;
  clearTimeout(state.timer);
  give(state);
  say(state, "stop");
}

const need = (state, method) => {
  if (state.state === "inactive") {
    wrong(
      "InvalidStateError",
      `Failed to execute '${method}' on 'MediaRecorder': The MediaRecorder's state is 'inactive'.`
    );
  }
};

const count = (value, name) => {
  const number = Math.trunc(Number(value));
  return number >= 0 && number < 2 ** 32
    ? number
    : Number(value) >>> 0 || (void name, 0);
};

class MediaRecorder extends EventTarget {
  constructor(stream, options) {
    const failed = "Failed to construct 'MediaRecorder': ";
    if (!arguments.length) {
      refuse(`${failed}1 argument required, but only 0 present.`);
    }
    if (!(stream instanceof MediaStream)) {
      refuse(`${failed}parameter 1 is not of type 'MediaStream'.`);
    }
    super();
    const given = dictionary(options, "parameter 2");
    const read = (name) =>
      given[name] === undefined ? undefined : count(given[name], name);
    const mode = given.audioBitrateMode;
    if (mode !== undefined && !["constant", "variable"].includes(`${mode}`)) {
      refuse(`${failed}The provided value '${mode}' is not a valid BitrateMode.`);
    }
    let audio = read("audioBitsPerSecond") ?? 128000;
    const all = read("bitsPerSecond");
    const type = given.mimeType === undefined ? "" : `${given.mimeType}`;
    let video = read("videoBitsPerSecond") ?? 2500000;
    if (all !== undefined) {
      audio = Math.min(510000, Math.max(5000, Math.trunc(all / 10)));
      video = Math.max(75000, all - audio);
    }
    const format = readType(type);
    if (!format) {
      wrong(
        "NotSupportedError",
        `${failed}Failed to initialize native MediaRecorder the type provided (${type}) is not supported.`
      );
    }
    states.set(this, {
      kind: "recorder",
      audioBitrateMode: `${mode ?? "variable"}`,
      audioBitsPerSecond: audio,
      before: 0,
      format,
      mimeType: type,
      round: 0,
      self: this,
      state: "inactive",
      stream,
      videoBitsPerSecond: video
    });
  }
  static isTypeSupported(type) {
    if (!arguments.length) {
      refuse(
        "Failed to execute 'isTypeSupported' on 'MediaRecorder': 1 argument required, but only 0 present."
      );
    }
    return readType(`${type}`) !== undefined;
  }
  start(timeslice) {
    const state = own(this, "recorder");
    const failed = "Failed to execute 'start' on 'MediaRecorder': ";
    const slice =
      timeslice === undefined ? undefined : Math.max(0, Number(timeslice) | 0);
    if (state.state !== "inactive") {
      wrong(
        "InvalidStateError",
        `${failed}The MediaRecorder's state is '${state.state}'.`
      );
    }
    const { codecs, kind } = state.format;
    const all = state.stream.getTracks();
    if (!all.length) {
      wrong(
        "NotSupportedError",
        `${failed}The MediaRecorder cannot start because there are no audio or video tracks available.`
      );
    }
    const live = all.filter(({ readyState }) => readyState === "live");
    const video =
      kind === "audio" ? undefined : live.find((track) => track.kind === "video");
    const audio = live.find((track) => track.kind === "audio");
    const tracks = [];
    if (video) {
      const { height, width } = video.getSettings();
      const codec = codecs.find((name) => name !== "opus") ?? "vp8";
      tracks.push({ codec, height, kind: "video", source: video, width });
    }
    if (audio) {
      tracks.push({
        codec: "opus",
        kind: "audio",
        left: new Float32Array(0),
        packets: 0,
        place: -1,
        source: audio
      });
    }
    if (!tracks.length || !tracks.every(({ codec }) => ENGINES[codec]())) {
      wrong(
        "NotSupportedError",
        `${failed}There was an error starting the MediaRecorder.`
      );
    }
    for (const [i, track] of tracks.entries()) {
      track.id = i + 1;
      track.engine =
        track.kind === "video"
          ? host("codec", "vpx encoder", {
              bitrate: state.videoBitsPerSecond,
              constant: false,
              height: track.height,
              vp9: track.codec === "vp9",
              width: track.width
            })
          : host("codec", "opus encoder", {
              application: 2049,
              bitrate: Math.min(510000, Math.max(6000, state.audioBitsPerSecond)),
              complexity: 9,
              dtx: 0,
              fec: 0,
              loss: 0,
              numberOfChannels: 2,
              sampleRate: RATE,
              variable: Number(state.audioBitrateMode !== "constant")
            });
    }
    const rate = video?.getSettings().frameRate || 30;
    Object.assign(state, {
      before: 0,
      cluster: undefined,
      data: [header(tracks)],
      sent: 0,
      since: performance.now(),
      slice,
      state: "recording",
      step: Math.min(100, Math.max(20, 1000 / rate)),
      tracks,
      type: codecs.length
        ? state.mimeType
        : `${kind || (video ? "video" : "audio")}/webm;codecs=${tracks
            .map(({ codec }) => codec)
            .join()}`
    });
    state.round++;
    task(() => {
      state.mimeType = state.type;
      dispatch(this, new Event("start"));
    });
    tick(state);
  }
  stop() {
    const state = own(this, "recorder");
    if (state.state !== "inactive") {
      end(state);
    }
  }
  pause() {
    const state = own(this, "recorder");
    need(state, "pause");
    if (state.state === "recording") {
      state.before = elapsed(state);
      state.state = "paused";
      say(state, "pause");
    }
  }
  resume() {
    const state = own(this, "recorder");
    need(state, "resume");
    if (state.state === "paused") {
      state.since = performance.now();
      state.state = "recording";
      state.tracks.forEach((track) => (track.place = -1));
      say(state, "resume");
    }
  }
  requestData() {
    const state = own(this, "recorder");
    need(state, "requestData");
    give(state);
  }
}
readable(
  MediaRecorder,
  "recorder",
  "audioBitrateMode",
  "audioBitsPerSecond",
  "mimeType",
  "state",
  "stream",
  "videoBitsPerSecond"
);
handlers(MediaRecorder, "dataavailable", "error", "pause", "resume", "start", "stop");

return web({
  MediaRecorder
});
