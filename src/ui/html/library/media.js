// WebM files and MediaSource. This reads the container and says at every moment which
// picture and which sound an audio or video element plays: see dom_player.h. The engine
// decodes Opus, VP8 and VP9 (dom_media_codecs.h).
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};
const RATE = 48000;

// ---- Types

const known = {};
const has = (name) => (known[name] ??= host("codec", name, {}) !== undefined);
const CODECS = [
  ["video", /^(vp8(\.0)?|vp9(\.0)?|vp09\.00\.\d\d\.08(\.\d\d){0,5})$/, "vpx decoder"],
  ["audio", /^opus$/, "opus decoder"]
];

/** Reads TYPE: its codecs are undefined if it names none, and null if one is unknown. */
function readType(type) {
  const [, kind, rest] = /^\s*(video|audio)\/webm\s*(;.*)?$/i.exec(type) ?? [];
  if (!kind) {
    return undefined;
  }
  const listed = /;\s*codecs\s*=\s*("([^"]*)"|([^;\s]*))/i.exec(rest ?? "");
  const text = listed?.[2] ?? listed?.[3];
  if (!text) {
    return { kind: kind.toLowerCase(), codecs: undefined };
  }
  const codecs = text.split(",").map((name) => {
    const [sort, , engine] =
      CODECS.find(([, pattern]) => pattern.test(name.trim())) ?? [];
    return sort && has(engine) && (sort === "audio" || kind.toLowerCase() === "video")
      ? sort
      : undefined;
  });
  return {
    kind: kind.toLowerCase(),
    codecs: codecs.includes(undefined) ? null : codecs
  };
}

function canPlay(type) {
  const { codecs } = readType(type) ?? { codecs: null };
  return codecs === null ? "" : codecs ? "probably" : "maybe";
}

// ---- The container

const EBML = 0x1a45dfa3;
const SEGMENT = 0x18538067;
const CLUSTER = 0x1f43b675;
const BROKEN = new Error("The media data is broken.");

/** The number at AT, which says its own length, or undefined if it is not all there. */
function number(bytes, at, keep) {
  const first = bytes[at];
  if (first === undefined) {
    return undefined;
  }
  const size = Math.clz32(first) - 23;
  if (size > 8) {
    throw BROKEN;
  }
  if (at + size > bytes.length) {
    return undefined;
  }
  let value = keep ? first : first & (255 >> size);
  let unknown = (first | (255 << (8 - size))) % 256 === 255;
  for (let i = 1; i < size; i++) {
    value = value * 256 + bytes[at + i];
    unknown &&= bytes[at + i] === 255;
  }
  return { size, value: unknown && !keep ? Infinity : value };
}

const whole = (bytes) => bytes.reduce((value, byte) => value * 256 + byte, 0);
function real(bytes) {
  const data = new DataView(bytes.slice().buffer);
  return bytes.length === 4
    ? data.getFloat32(0)
    : bytes.length === 8
      ? data.getFloat64(0)
      : 0;
}

/** The parts of an element, by what they are. */
function parts(bytes) {
  const result = [];
  for (let at = 0; at < bytes.length;) {
    const id = number(bytes, at, true);
    const size = id && number(bytes, at + id.size);
    if (!size || at + id.size + size.size + size.value > bytes.length) {
      throw BROKEN;
    }
    const from = at + id.size + size.size;
    result.push([id.value, bytes.subarray(from, from + size.value)]);
    at = from + size.value;
  }
  return result;
}

const part = (list, id) => list.find(([name]) => name === id)?.[1];

/** The name of the key that a track is encrypted with, or undefined. */
function readSecret(list) {
  const [[, encoding] = []] = parts(part(list, 0x6d80) ?? []);
  if (!encoding) {
    return undefined;
  }
  const encryption = parts(part(parts(encoding), 0x5035) ?? []);
  const name = part(encryption, 0x47e2);
  if (!name || whole(part(encryption, 0x47e1) ?? []) !== 5) {
    throw BROKEN; // compressed, or not with AES
  }
  return name.slice();
}

function readTrack(bytes) {
  const list = parts(bytes);
  const secret = readSecret(list);
  const codec = String.fromCharCode(...(part(list, 0x86) ?? []));
  const id = whole(part(list, 0xd7) ?? []);
  const length = whole(part(list, 0x23e383) ?? []) / 1000 || undefined;
  if (codec === "V_VP8" || codec === "V_VP9") {
    const size = parts(part(list, 0xe0) ?? []);
    const [width, height] = [0xb0, 0xba].map((name) => whole(part(size, name) ?? []));
    return { codec, frames: [], height, id, kind: "video", length, secret, width };
  }
  if (codec === "A_OPUS") {
    const head = part(list, 0x63a2) ?? [];
    const channels = head[9] || 2;
    return channels > 2
      ? undefined
      : {
          channels,
          codec,
          delay: head.length >= 12 ? head[10] + head[11] * 256 : 0,
          frames: [],
          id,
          kind: "audio",
          length,
          secret
        };
  }
  return undefined;
}

/** How long a packet of Opus sounds, in microseconds. */
function opusLength(data) {
  const kind = data[0] >> 3;
  const size =
    kind < 12
      ? [10000, 20000, 40000, 60000][kind & 3]
      : kind < 16
        ? [10000, 20000][kind & 1]
        : [2500, 5000, 10000, 20000][kind & 3];
  const count = [1, 2, 2, (data[1] ?? 0) & 63][data[0] & 3];
  return size * count;
}

/** Takes a container apart as its bytes come in. TELL gets what is in there. */
function reader(tell) {
  let rest = new Uint8Array(0);
  let scale = 1000; // microseconds in a unit
  let start = 0;
  let duration;
  let ready = false;
  const block = (bytes, key, length) => {
    const track = number(bytes, 0);
    if (!track || bytes.length < track.size + 3) {
      throw BROKEN;
    }
    const at = track.size;
    const flags = bytes[at + 2];
    if (flags & 6) {
      throw BROKEN; // several frames in a block, which nothing here writes
    }
    tell.frame({
      track: track.value,
      time: (start + ((((bytes[at] << 8) | bytes[at + 1]) << 16) >> 16)) * scale,
      key: key ?? Boolean(flags & 128),
      length: length && length * scale,
      data: bytes.slice(at + 3)
    });
  };
  const known = {
    [EBML]() {
      ready = false;
    },
    0x1549a966(bytes) {
      const list = parts(bytes);
      scale = whole(part(list, 0x2ad7b1) ?? [15, 66, 64]) / 1000;
      const length = part(list, 0x4489);
      duration = length && (real(length) * scale) / 1e6;
    },
    0x1654ae6b(bytes) {
      const list = parts(bytes).map(([, track]) => readTrack(track));
      if (list.includes(undefined) || !list.length) {
        throw BROKEN;
      }
      ready = true;
      tell.start(list, duration);
    },
    0xe7(bytes) {
      start = whole(bytes);
    },
    0xa3: (bytes) => block(bytes),
    0xa0(bytes) {
      const list = parts(bytes);
      const length = part(list, 0x9b);
      block(part(list, 0xa1) ?? bytes, !part(list, 0xfb), length && whole(length));
    }
  };
  const others = [
    0xec, 0xbf, 0x114d9b74, 0x1c53bb6b, 0x1043a770, 0x1254c367, 0x1941a469
  ];
  const inner = [0xa7, 0xab, 0x5854];
  return {
    get partly() {
      return rest.length > 0;
    },
    reset() {
      rest = new Uint8Array(0);
    },
    read(bytes) {
      const all = new Uint8Array(rest.length + bytes.length);
      all.set(rest);
      all.set(bytes, rest.length);
      let at = 0;
      while (at < all.length) {
        const id = number(all, at, true);
        const size = id && number(all, at + id.size);
        if (!size) {
          break;
        }
        const from = at + id.size + size.size;
        if (id.value === SEGMENT || id.value === CLUSTER) {
          if (id.value === CLUSTER && !ready) {
            throw BROKEN;
          }
          at = from;
          continue;
        }
        const action = known[id.value];
        if (!action && !others.includes(id.value) && !inner.includes(id.value)) {
          throw BROKEN;
        }
        if (from + size.value > all.length) {
          break;
        }
        action?.(all.subarray(from, from + size.value));
        at = from + size.value;
      }
      rest = all.slice(at);
    }
  };
}

// ---- What plays

const end = (frame) => frame.time + frame.length;

/** The place in FRAMES of the last one that begins at TIME or before it, or -1. */
function place(frames, time) {
  let low = 0;
  let high = frames.length;
  while (low < high) {
    const middle = (low + high) >> 1;
    if (frames[middle].time <= time) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  return low - 1;
}

/** Gives the frames that say nothing about it the time up to the next one. */
function measure(track) {
  const { frames } = track;
  frames.forEach((frame, i) => {
    if (!frame.exact) {
      const next = frames[i + 1]?.time;
      const before = frames[i - 1]?.length;
      const length = next === undefined ? undefined : next - frame.time;
      frame.length =
        length > 0 && length < 1e6 ? length : (track.length ?? before ?? 40000);
    }
  });
}

/** The parts of the time, in microseconds, that FRAMES cover. */
function covered(frames) {
  const result = [];
  for (const frame of frames) {
    const last = result.at(-1);
    if (last && frame.time - last[1] <= 100000) {
      last[1] = Math.max(last[1], end(frame));
    } else {
      result.push([Math.max(0, frame.time), end(frame)]);
    }
  }
  return result;
}

function common(one, other) {
  const result = [];
  for (const [a, b] of one) {
    for (const [c, d] of other) {
      if (Math.max(a, c) < Math.min(b, d)) {
        result.push([Math.max(a, c), Math.min(b, d)]);
      }
    }
  }
  return result;
}

const hex = (bytes) =>
  Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");

/** The key of TRACK that ELEMENT has now, or undefined. */
function keyOf(track, element) {
  const keys = element && states.get(host("media", element, "mediaKeys"));
  const name = track.secret && hex(track.secret);
  for (const { found } of keys?.sessions ?? []) {
    if (found.get(name)?.status === "usable") {
      return found.get(name).value;
    }
  }
  return undefined;
}

/** The data of FRAME, which may be encrypted with the KEY of its track. */
function clear(track, { data }) {
  if (!track.secret) {
    return data;
  }
  if (!(data[0] & 1)) {
    return data.subarray(1);
  }
  const counter = new Uint8Array(16);
  counter.set(data.subarray(1, 9));
  if (!(data[0] & 2)) {
    return host("decrypt", track.key, counter, data.slice(9));
  }
  // Clear and encrypted parts take turns, and the encrypted ones form one text.
  const count = data[9];
  const from = 10 + 4 * count;
  const ends = Array.from({ length: count }, (_, i) =>
    whole(data.subarray(10 + 4 * i, 14 + 4 * i))
  );
  const marks = [0, ...ends, data.length - from];
  const body = data.slice(from);
  const secret = [];
  for (let i = 1; i + 1 < marks.length; i += 2) {
    secret.push(...body.subarray(marks[i], marks[i + 1]));
  }
  const plain = host("decrypt", track.key, counter, Uint8Array.from(secret));
  let at = 0;
  for (let i = 1; i + 1 < marks.length; i += 2) {
    const size = marks[i + 1] - marks[i];
    body.set(plain.subarray(at, at + size), marks[i]);
    at += size;
  }
  return body;
}

/** The pictures of TRACK. Each one changes the one before it, up to a key frame. */
function pictures(track) {
  let engine;
  let last; // the frame that the engine decoded last
  return (time) => {
    const { frames } = track;
    const index = Math.max(0, place(frames, time));
    const frame = frames[index];
    if (!frame || frame === last) {
      return null;
    }
    let from = index;
    while (from > 0 && !frames[from].key && frames[from - 1] !== last) {
      from--;
    }
    if (!frames[from].key && frames[from - 1] !== last) {
      return null;
    }
    if (frames[from].key || !engine) {
      engine ??= host("codec", "vpx decoder", { vp9: track.codec === "V_VP9" });
    }
    let picture;
    for (; from <= index; from++) {
      const result = host("frame", engine, clear(track, frames[from]), {});
      if (typeof result === "string") {
        throw new DOMException(result, "EncodingError");
      }
      picture = result || picture;
    }
    last = frame;
    return picture ?? null;
  };
}

/** The sound of TRACK: a function that gives COUNT frames for two speakers. */
function sound(track) {
  const { channels, delay } = track;
  const own = (frame) => Math.round((frame.time * RATE) / 1e6) - delay;
  let engine;
  let now; // the packet that sounds: its frame, first and last sample, and the samples
  const decode = (frame, start) => {
    const data = host("frame", engine, clear(track, frame));
    if (typeof data === "string") {
      throw new DOMException(data, "EncodingError");
    }
    now = { data, end: start + data.length / channels, frame, start };
  };
  const find = (sample) => {
    const { frames } = track;
    if (now && sample >= now.end) {
      const next = frames[place(frames, now.frame.time) + 1];
      const start = next && own(next);
      if (next && start - now.end < RATE / 50 && sample - now.end < RATE / 50) {
        decode(next, Math.abs(start - now.end) < RATE / 50 ? now.end : start);
        return sample < now.end;
      }
    }
    const index = place(frames, ((sample + delay) * 1e6) / RATE + 1000);
    const frame = frames[index];
    if (!frame || sample >= own(frame) + (frame.length * RATE) / 1e6 + 480) {
      return false;
    }
    // The decoder needs some of the sound before to find its way.
    engine = host("codec", "opus decoder", { numberOfChannels: channels });
    for (let i = Math.max(0, index - 4); i <= index; i++) {
      decode(frames[i], own(frames[i]));
    }
    return sample >= now.start && sample < now.end;
  };
  return (from, count, rate) => {
    const result = new Float32Array(count * 2);
    for (let i = 0; i < count; i++) {
      const sample = Math.floor(from + i * rate);
      if ((!now || sample < now.start || sample >= now.end) && !find(sample)) {
        break;
      }
      const at = (sample - now.start) * channels;
      result[2 * i] = now.data[at];
      result[2 * i + 1] = now.data[at + channels - 1];
    }
    return result;
  };
}

/** What dom_player.h asks about the media of an element. All times are in seconds. */
class Player {
  constructor() {
    this.tracks = [];
    this.duration = NaN;
  }
  /** New tracks have come in. */
  prepare() {
    const video = this.tracks.find(({ kind }) => kind === "video");
    const audio = this.tracks.find(({ kind }) => kind === "audio");
    this.sound = audio ? sound(audio) : null;
    this.look = video ? pictures(video) : null;
    for (const { secret } of this.tracks) {
      if (secret) {
        const init = { initData: secret.slice().buffer, initDataType: "webm" };
        task(() => dispatch(this.element, new MediaEncryptedEvent("encrypted", init)));
      }
    }
  }
  /** Whether a key is missing. The element hears of it once. */
  locked() {
    const locked = this.tracks.filter((track) => {
      track.key = track.secret && keyOf(track, this.element);
      return track.secret && !track.key;
    });
    if (!locked.length) {
      this.asked = false;
    } else if (!this.asked && this.tracks.some(({ frames }) => frames.length)) {
      this.asked = true;
      say(this.element, "waitingforkey");
    }
    return locked.length > 0;
  }
  picture(time) {
    return this.look && !this.locked() ? this.look(Math.round(time * 1e6)) : null;
  }
  ranges() {
    return this.duration > 0 ? [[0, this.duration]] : [];
  }
  buffered() {
    return this.ranges().flat();
  }
  seekable() {
    return this.buffered();
  }
  /** Up to when it can play from TIME on, or -1 if there is nothing. */
  until(time) {
    const found = this.ranges().find(([a, b]) => a <= time + 0.1 && time <= b + 1e-6);
    return !found ? -1 : this.locked() ? time : found[1];
  }
  close() {}
}

/** The player of a whole file for ELEMENT, or null if it cannot be played. */
function open(bytes, element) {
  const player = new Player();
  player.element = element;
  const byId = new Map();
  try {
    reader({
      start(tracks, duration) {
        player.duration = duration;
        player.tracks = tracks;
        tracks.forEach((track) => byId.set(track.id, track));
      },
      frame({ track, ...frame }) {
        const to = byId.get(track);
        if (to?.kind === "audio") {
          frame.length = opusLength(frame.data);
        }
        frame.exact = Boolean(frame.length);
        to?.frames.push(frame);
      }
    }).read(bytes);
  } catch (error) {
    if (error !== BROKEN) {
      throw error;
    }
  }
  const { tracks } = player;
  if (!tracks.some(({ frames }) => frames.length)) {
    return null;
  }
  for (const track of tracks) {
    track.frames.sort((a, b) => a.time - b.time);
    measure(track);
  }
  // A recording does not say how long it is.
  player.duration ??=
    Math.max(...tracks.map(({ frames }) => (frames.length ? end(frames.at(-1)) : 0))) /
    1e6;
  player.prepare();
  return player;
}

// ---- MediaSource

const state = (object) => own(object, "media source");
const say = (target, type) => task(() => dispatch(target, new Event(type)));
const sentence = (method, message, on = "SourceBuffer") =>
  `Failed to execute '${method}' on '${on}': ${message}`;

class SourceBufferList extends Hidden {
  get length() {
    return own(this, "source buffers").list.length;
  }
}
handlers(SourceBufferList, "addsourcebuffer", "removesourcebuffer");

function change(object, list) {
  const target = own(object, "source buffers");
  const grown = list.length > target.list.length;
  if (list.length === target.list.length) {
    return;
  }
  for (let i = 0; i < Math.max(list.length, target.list.length); i++) {
    if (i < list.length) {
      Object.defineProperty(object, i, {
        value: list[i],
        configurable: true,
        enumerable: true
      });
    } else {
      delete object[i];
    }
  }
  target.list = list;
  say(object, grown ? "addsourcebuffer" : "removesourcebuffer");
}

/** The media of a source: the frames that its buffers hold. */
class Streamed extends Player {
  constructor(source) {
    super();
    this.source = source;
  }
  ranges() {
    const { ended, buffers } = this.source;
    const active = buffers.filter(({ tracks }) => tracks.length);
    if (!active.length) {
      return [];
    }
    const lists = active.map((buffer) => bufferRanges(buffer, ended));
    const last = Math.max(0, ...lists.map((list) => list.at(-1)?.[1] ?? 0));
    if (ended) {
      lists.forEach((list) => list.length && (list.at(-1)[1] = last));
    }
    return lists
      .reduce((all, list) => common(all, list))
      .map((range) => range.map((time) => time / 1e6));
  }
  seekable() {
    const { live } = this.source;
    if (Number.isNaN(this.duration)) {
      return [];
    }
    if (this.duration !== Infinity) {
      return this.duration > 0 ? [0, this.duration] : [];
    }
    const ranges = this.ranges();
    if (live) {
      return ranges.length
        ? [Math.min(live[0], ranges[0][0]), Math.max(live[1], ranges.at(-1)[1])]
        : live;
    }
    return ranges.length ? [0, ranges.at(-1)[1]] : [];
  }
  close() {
    const { source } = this;
    if (source.element) {
      source.element = undefined;
      source.open = source.ended = false;
      source.player.duration = NaN;
      for (const buffer of source.buffers) {
        buffer.removed = true;
        buffer.round++;
      }
      source.buffers = [];
      change(source.active, []);
      change(source.list, []);
      say(source.self, "sourceclose");
    }
  }
}

/** What the tracks of BUFFER have in common, in microseconds. */
function bufferRanges({ tracks }, ended) {
  if (!tracks.length) {
    return [];
  }
  const lists = tracks.map(({ frames }) => covered(frames));
  const last = Math.max(0, ...lists.map((list) => list.at(-1)?.[1] ?? 0));
  if (ended) {
    lists.forEach((list) => list.length && (list.at(-1)[1] = last));
  }
  return lists.reduce((all, list) => common(all, list));
}

const highest = (buffers) =>
  Math.max(
    0,
    ...buffers.flatMap(({ tracks }) =>
      tracks.map(({ frames }) => (frames.length ? end(frames.at(-1)) : 0))
    )
  ) / 1e6;

function setDuration(source, value) {
  const { element, player } = source;
  if (Object.is(player.duration, value)) {
    return;
  }
  player.duration = value;
  if (element && host("media", element, "readyState") > 0) {
    host("media", element, "duration", value);
    say(element, "durationchange");
  }
}

/** Tells the element of SOURCE what it can do with the media that is there now. */
function refresh(source) {
  const { buffers, element, player } = source;
  if (!element || !buffers.length || buffers.some(({ tracks }) => !tracks.length)) {
    return;
  }
  const step = host("media", element, "readyState");
  if (step === 0) {
    host("media", element, "duration", player.duration);
    host("media", element, "readyState", 1);
    say(element, "durationchange");
    const picture = player.tracks.find(({ kind }) => kind === "video");
    if (picture) {
      host("media", element, "videoWidth", picture.width);
      host("media", element, "videoHeight", picture.height);
      say(element, "resize");
    }
    say(element, "loadedmetadata");
  }
  const time = element.currentTime;
  const until = player.until(time);
  if (until > time || (source.ended && until >= 0)) {
    if (!source.shown) {
      source.shown = true;
      say(element, "loadeddata");
    }
    if (step < 3) {
      host("media", element, "readyState", 4);
      say(element, "canplay");
      say(element, "canplaythrough");
    }
    say(element, "progress");
  }
  host("media go", element);
}

/** The frames of TRACK from START to END are gone, and those that build on them. */
function cut(track, start, stop) {
  let gone = false;
  track.frames = track.frames.filter((frame) => {
    gone = (frame.time >= start && frame.time < stop) || (gone && !frame.key);
    return !gone;
  });
}

/** Puts FRAMES that came in one go into BUFFER. */
function store(buffer, incoming) {
  let last = -1;
  for (const track of buffer.tracks) {
    const frames = [];
    for (const frame of incoming.filter((one) => one.track === track)) {
      frame.length =
        track.kind === "audio"
          ? opusLength(frame.data)
          : (frame.length ?? track.length);
      frame.exact = frame.length !== undefined;
      frames.push(frame);
    }
    if (!frames.length) {
      continue;
    }
    measure({ ...track, frames });
    const kept = [];
    for (const frame of frames) {
      if (buffer.mode === "sequence" && buffer.group !== undefined) {
        buffer.offset = buffer.group - frame.time;
        buffer.group = undefined;
      }
      frame.time += buffer.offset;
      if (
        frame.time < buffer.windowStart * 1e6 - (track.kind === "audio" ? 10000 : 0) ||
        end(frame) > buffer.windowEnd * 1e6
      ) {
        track.fresh = true;
        continue;
      }
      if (track.fresh && !frame.key) {
        continue;
      }
      track.fresh = false;
      kept.push(frame);
      last = Math.max(last, end(frame));
    }
    if (kept.length) {
      cut(track, kept[0].time, end(kept.at(-1)));
      track.frames = [...track.frames, ...kept].sort((a, b) => a.time - b.time);
      measure(track);
    }
  }
  if (last >= 0) {
    buffer.last = last;
    const { source } = buffer;
    if (highest(source.buffers) > source.player.duration) {
      setDuration(source, highest(source.buffers));
    }
  }
}

/** Runs ACTION for BUFFER while it is updating. */
function update(buffer, action) {
  buffer.updating = true;
  say(buffer.self, "updatestart");
  const round = ++buffer.round;
  task(() => {
    if (buffer.round !== round) {
      return;
    }
    let ok = true;
    try {
      action();
    } catch (error) {
      if (error !== BROKEN) {
        throw error;
      }
      ok = false;
    }
    buffer.updating = false;
    say(buffer.self, ok ? "update" : "error");
    say(buffer.self, "updateend");
    if (ok) {
      refresh(buffer.source);
    } else {
      finish(buffer.source, "decode");
    }
  });
}

/** No more media comes in. */
function finish(source, error) {
  source.ended = true;
  source.open = false;
  say(source.self, "sourceended");
  if (error) {
    const early = host("media", source.element, "readyState") === 0;
    host("media fail", source.element, early ? 4 : error === "network" ? 2 : 3);
    return;
  }
  setDuration(source, highest(source.buffers));
  refresh(source);
}

function reopen(source) {
  if (source.ended) {
    source.ended = false;
    source.open = true;
    say(source.self, "sourceopen");
  }
}

const TOO_MUCH = 150e6;
const BUSY =
  "This SourceBuffer is still processing an 'appendBuffer' or 'remove' operation.";
const REMOVED = "This SourceBuffer has been removed from the parent media source.";

/** The state of a buffer that may change now. ACTION is what it is asked for. */
function idle(object, action, on) {
  const buffer = own(object, "source buffer");
  const text = (message) =>
    action === undefined
      ? `Failed to set the '${on}' property on 'SourceBuffer': ${message}`
      : sentence(action, message);
  if (buffer.removed) {
    wrong("InvalidStateError", text(REMOVED));
  }
  if (buffer.updating) {
    wrong("InvalidStateError", text(BUSY));
  }
  return buffer;
}

const finite = (value, name, infinite) => {
  const result = Number(value);
  if (!Number.isFinite(result) && !(infinite && !Number.isNaN(result))) {
    refuse(
      `Failed to set the '${name}' property on 'SourceBuffer': The provided double value is non-finite.`
    );
  }
  return result;
};

const seconds = (time) => time / 1e6;

class SourceBuffer extends Hidden {
  get mode() {
    return own(this, "source buffer").mode;
  }
  set mode(value) {
    if (value !== "segments" && value !== "sequence") {
      return;
    }
    const buffer = idle(this, undefined, "mode");
    reopen(buffer.source);
    if (value === "sequence") {
      buffer.group = buffer.last;
    }
    buffer.mode = value;
  }
  get updating() {
    return own(this, "source buffer").updating;
  }
  get buffered() {
    const buffer = own(this, "source buffer");
    if (buffer.removed) {
      wrong(
        "InvalidStateError",
        `Failed to read the 'buffered' property from 'SourceBuffer': ${REMOVED}`
      );
    }
    return host(
      "time ranges",
      bufferRanges(buffer, buffer.source.ended).flat().map(seconds)
    );
  }
  get timestampOffset() {
    return own(this, "source buffer").offset / 1e6;
  }
  set timestampOffset(value) {
    const offset = finite(value, "timestampOffset");
    const buffer = idle(this, undefined, "timestampOffset");
    reopen(buffer.source);
    buffer.offset = offset * 1e6;
    if (buffer.mode === "sequence") {
      buffer.group = buffer.offset;
    }
  }
  get appendWindowStart() {
    return own(this, "source buffer").windowStart;
  }
  set appendWindowStart(value) {
    const start = finite(value, "appendWindowStart");
    const buffer = idle(this, undefined, "appendWindowStart");
    if (start < 0 || start >= buffer.windowEnd) {
      refuse("The appendWindowStart is outside its range.");
    }
    buffer.windowStart = start;
  }
  get appendWindowEnd() {
    return own(this, "source buffer").windowEnd;
  }
  set appendWindowEnd(value) {
    const stop = Number(value);
    const buffer = idle(this, undefined, "appendWindowEnd");
    if (!(stop > buffer.windowStart)) {
      refuse("The appendWindowEnd is outside its range.");
    }
    buffer.windowEnd = stop;
  }
  appendBuffer(data) {
    if (!ArrayBuffer.isView(data) && !(data instanceof ArrayBuffer)) {
      refuse(
        sentence(
          "appendBuffer",
          "parameter 1 is not of type 'ArrayBuffer' or 'ArrayBufferView'."
        )
      );
    }
    const buffer = idle(this, "appendBuffer");
    const { source } = buffer;
    if (source.element && host("media", source.element, "error")) {
      wrong(
        "InvalidStateError",
        sentence("appendBuffer", "The HTMLMediaElement.error attribute is not null.")
      );
    }
    reopen(source);
    const bytes = (
      ArrayBuffer.isView(data)
        ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
        : new Uint8Array(data)
    ).slice();
    const held = buffer.tracks.reduce(
      (sum, { frames }) =>
        frames.reduce((size, frame) => size + frame.data.length, sum),
      bytes.length
    );
    if (held > TOO_MUCH) {
      wrong(
        "QuotaExceededError",
        sentence("appendBuffer", "The SourceBuffer is full, and cannot free space.")
      );
    }
    update(buffer, () => {
      buffer.incoming = [];
      try {
        buffer.reader.read(bytes);
      } finally {
        store(buffer, buffer.incoming);
      }
    });
  }
  abort() {
    const buffer = own(this, "source buffer");
    if (buffer.removed) {
      wrong("InvalidStateError", sentence("abort", REMOVED));
    }
    if (!buffer.source.open) {
      wrong(
        "InvalidStateError",
        sentence("abort", "The parent media source's readyState is not 'open'.")
      );
    }
    if (buffer.updating) {
      buffer.round++;
      buffer.updating = false;
      say(this, "abort");
      say(this, "updateend");
    }
    buffer.reader.reset();
    buffer.windowStart = 0;
    buffer.windowEnd = Infinity;
    buffer.tracks.forEach((track) => (track.fresh = true));
  }
  changeType(type) {
    if (!arguments.length) {
      refuse(sentence("changeType", "1 argument required, but only 0 present."));
    }
    if (`${type}` === "") {
      refuse(sentence("changeType", "The type provided is empty"));
    }
    const buffer = idle(this, "changeType");
    if (!MediaSource.isTypeSupported(type)) {
      wrong(
        "NotSupportedError",
        sentence("changeType", `The type provided ('${type}') is not supported.`)
      );
    }
    reopen(buffer.source);
    buffer.reader.reset();
    buffer.type = readType(`${type}`);
  }
  remove(start, stop) {
    if (arguments.length < 2) {
      refuse(
        sentence(
          "remove",
          `2 arguments required, but only ${arguments.length} present.`
        )
      );
    }
    const from = finite(start, "start");
    const to = Number(stop);
    const buffer = idle(this, "remove");
    const { duration } = buffer.source.player;
    if (Number.isNaN(duration) || from < 0 || from > duration) {
      refuse(
        sentence(
          "remove",
          `The start provided (${from}) is outside the range (0, ${duration}).`
        )
      );
    }
    if (!(to > from)) {
      refuse(
        sentence(
          "remove",
          `The end value provided (${to}) must be greater than the start value provided (${from}).`
        )
      );
    }
    reopen(buffer.source);
    update(buffer, () =>
      buffer.tracks.forEach((track) => cut(track, from * 1e6, to * 1e6))
    );
  }
}
handlers(SourceBuffer, "abort", "error", "update", "updateend", "updatestart");

/** The tracks that come in for BUFFER take the place of the ones it has. */
function begin(buffer, tracks, duration) {
  const { source, type } = buffer;
  const before = buffer.tracks;
  for (const track of tracks) {
    const old = before.find(({ kind }) => kind === track.kind);
    if ((before.length && !old) || !type.codecs.includes(track.kind)) {
      throw BROKEN;
    }
    track.frames = old?.frames ?? [];
    track.fresh = true;
  }
  buffer.tracks = tracks;
  if (before.length) {
    return;
  }
  source.player.tracks = source.buffers.flatMap((one) => one.tracks);
  source.player.prepare();
  change(
    source.active,
    source.buffers.filter((one) => one.tracks.length).map(({ self }) => self)
  );
  if (Number.isNaN(source.player.duration)) {
    setDuration(source, duration ?? Infinity);
  }
}

class MediaSource extends EventTarget {
  constructor() {
    super();
    const source = {
      kind: "media source",
      active: create(SourceBufferList, { kind: "source buffers", list: [] }),
      buffers: [],
      list: create(SourceBufferList, { kind: "source buffers", list: [] }),
      open: false,
      ended: false,
      self: this
    };
    source.player = new Streamed(source);
    states.set(this, source);
  }
  static get canConstructInDedicatedWorker() {
    return true;
  }
  static isTypeSupported(type) {
    if (!arguments.length) {
      refuse(
        sentence(
          "isTypeSupported",
          "1 argument required, but only 0 present.",
          "MediaSource"
        )
      );
    }
    return Boolean(readType(`${type}`)?.codecs);
  }
  get readyState() {
    const { ended, open } = state(this);
    return ended ? "ended" : open ? "open" : "closed";
  }
  get sourceBuffers() {
    return state(this).list;
  }
  get activeSourceBuffers() {
    return state(this).active;
  }
  get duration() {
    return state(this).player.duration;
  }
  set duration(value) {
    const source = state(this);
    const duration = Number(value);
    const text = (message) =>
      `Failed to set the 'duration' property on 'MediaSource': ${message}`;
    if (!(duration >= 0)) {
      refuse(
        text(
          Number.isNaN(duration)
            ? "The provided double value is non-finite."
            : `The value provided (${duration}) is less than the minimum bound (0).`
        )
      );
    }
    needOpen(source, text);
    if (source.buffers.some(({ updating }) => updating)) {
      wrong("InvalidStateError", text("The 'updating' attribute is true."));
    }
    if (duration < highest(source.buffers)) {
      wrong(
        "InvalidStateError",
        text(
          "Setting duration below highest presentation timestamp of any buffered coded frames is disallowed. Instead, first do asynchronous remove(newDuration, oldDuration) on all sourceBuffers, where newDuration < oldDuration."
        )
      );
    }
    setDuration(source, duration);
  }
  addSourceBuffer(type) {
    const source = state(this);
    const text = (message) => sentence("addSourceBuffer", message, "MediaSource");
    if (!arguments.length) {
      refuse(text("1 argument required, but only 0 present."));
    }
    const name = `${type}`;
    if (!name) {
      refuse(text("The type provided is empty"));
    }
    if (!MediaSource.isTypeSupported(name)) {
      wrong("NotSupportedError", text(`The type provided ('${name}') is unsupported.`));
    }
    needOpen(source, text);
    const buffer = {
      kind: "source buffer",
      incoming: [],
      last: 0,
      mode: "segments",
      offset: 0,
      removed: false,
      round: 0,
      source,
      tracks: [],
      type: readType(name),
      updating: false,
      windowEnd: Infinity,
      windowStart: 0
    };
    buffer.reader = reader({
      start: (tracks, duration) => {
        store(buffer, buffer.incoming);
        buffer.incoming = [];
        begin(buffer, tracks, duration);
      },
      frame: ({ track, ...frame }) => {
        const to = buffer.tracks.find(({ id }) => id === track);
        if (to) {
          buffer.incoming.push({ ...frame, track: to });
        }
      }
    });
    const object = create(SourceBuffer, buffer);
    source.buffers.push(buffer);
    change(
      source.list,
      source.buffers.map(({ self }) => self)
    );
    return object;
  }
  removeSourceBuffer(object) {
    const source = state(this);
    const text = (message) => sentence("removeSourceBuffer", message, "MediaSource");
    if (!(object instanceof SourceBuffer)) {
      refuse(text("parameter 1 is not of type 'SourceBuffer'."));
    }
    const buffer = own(object, "source buffer");
    if (!source.buffers.includes(buffer)) {
      wrong(
        "NotFoundError",
        text("The SourceBuffer provided is not contained in this MediaSource.")
      );
    }
    if (buffer.updating) {
      buffer.round++;
      buffer.updating = false;
      say(object, "abort");
      say(object, "updateend");
    }
    buffer.removed = true;
    source.buffers = source.buffers.filter((one) => one !== buffer);
    source.player.tracks = source.buffers.flatMap((one) => one.tracks);
    source.player.prepare();
    const objects = (list) => list.map(({ self }) => self);
    change(
      source.active,
      objects(source.buffers.filter(({ tracks }) => tracks.length))
    );
    change(source.list, objects(source.buffers));
  }
  endOfStream(error) {
    const source = state(this);
    const text = (message) => sentence("endOfStream", message, "MediaSource");
    if (error !== undefined && !["network", "decode"].includes(`${error}`)) {
      refuse(
        text(
          `The provided value '${error}' is not a valid enum value of type EndOfStreamError.`
        )
      );
    }
    needOpen(source, text);
    if (source.buffers.some(({ updating }) => updating)) {
      wrong(
        "InvalidStateError",
        text(
          "The 'updating' attribute is true on one or more of this MediaSource's SourceBuffers."
        )
      );
    }
    finish(source, error === undefined ? undefined : `${error}`);
  }
  setLiveSeekableRange(start, stop) {
    const source = state(this);
    const text = (message) => sentence("setLiveSeekableRange", message, "MediaSource");
    if (arguments.length < 2) {
      refuse(text(`2 arguments required, but only ${arguments.length} present.`));
    }
    const from = Number(start);
    const to = Number(stop);
    if (!Number.isFinite(from) || !Number.isFinite(to)) {
      refuse(text("The provided double value is non-finite."));
    }
    needOpen(source, text);
    if (from < 0 || from > to) {
      refuse(
        text(`The start value provided (${from}) is outside the range (0, ${to}).`)
      );
    }
    source.live = [from, to];
  }
  clearLiveSeekableRange() {
    const source = state(this);
    needOpen(source, (message) =>
      sentence("clearLiveSeekableRange", message, "MediaSource")
    );
    source.live = undefined;
  }
}
handlers(MediaSource, "sourceclose", "sourceended", "sourceopen");

function needOpen(source, text) {
  if (!source.open) {
    wrong("InvalidStateError", text("The MediaSource's readyState is not 'open'."));
  }
}

/** A key has come for the media of ELEMENT. */
function unlock(element, player) {
  if (!player || player.locked()) {
    return;
  }
  if (player.source) {
    refresh(player.source);
    return;
  }
  if (host("media", element, "readyState") < 4) {
    host("media", element, "readyState", 4);
    ["loadeddata", "canplay", "canplaythrough"].forEach((type) => say(element, type));
  }
  host("media go", element);
}

const media = {
  unlock,
  /** What PLAYER answers to NAME, or undefined if its media cannot be decoded. */
  ask(player, name, ...args) {
    try {
      if (name === "sound") {
        return player.sound?.(...args) ?? new Float32Array(args[1] * 2);
      }
      return player[name](...args) ?? null;
    } catch (error) {
      if (error.name === "EncodingError") {
        return undefined;
      }
      throw error;
    }
  },
  canPlay,
  isSource: (object) => states.get(object)?.kind === "media source",
  open,
  /** The player of the source OBJECT for ELEMENT, or null if another one plays it. */
  attach(object, element) {
    const source = states.get(object);
    if (source.open || source.ended) {
      return null;
    }
    source.element = source.player.element = element;
    source.shown = false;
    source.open = true;
    source.live = undefined;
    say(object, "sourceopen");
    return source.player;
  }
};

return web({
  _media: media,
  MediaSource,
  SourceBuffer,
  SourceBufferList
});
