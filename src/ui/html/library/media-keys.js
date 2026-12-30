// Encrypted media with the key system Clear Key. A page asks for keys here, and
// library/media.js finds the ones of an element to decrypt its media with.
const SYSTEM = "org.w3.clearkey";
const COMMON = "1077efecc0b24d02ace33c1e52e2fb4b"; // the system of keys that all can use
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};
const sentence = (method, on, message) =>
  `Failed to execute '${method}' on '${on}': ${message}`;
const need = (given, wanted, method, on) => {
  if (given < wanted) {
    const noun = wanted > 1 ? "arguments" : "argument";
    refuse(
      sentence(method, on, `${wanted} ${noun} required, but only ${given} present.`)
    );
  }
};

const view = (data, method, on, position = 1) => {
  if (!ArrayBuffer.isView(data) && !(data instanceof ArrayBuffer)) {
    refuse(
      sentence(
        method,
        on,
        `parameter ${position} is not of type 'ArrayBuffer' or 'ArrayBufferView'.`
      )
    );
  }
  return (
    ArrayBuffer.isView(data)
      ? new Uint8Array(data.buffer, data.byteOffset, data.byteLength)
      : new Uint8Array(data)
  ).slice();
};
const hex = (bytes) =>
  Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
const unhex = (text) =>
  Uint8Array.from({ length: text.length / 2 }, (_, i) =>
    parseInt(text.slice(2 * i, 2 * i + 2), 16)
  );
/** The bytes that TEXT holds as base64url, or undefined. */
const decode = (text) =>
  typeof text === "string" && /^[\w-]*$/.test(text) && text.length % 4 !== 1
    ? Uint8Array.from(atob(text.replaceAll("-", "+").replaceAll("_", "/")), (part) =>
        part.charCodeAt(0)
      )
    : undefined;
const encode = (bytes) =>
  btoa(String.fromCharCode(...bytes))
    .replaceAll("+", "-")
    .replaceAll("/", "_")
    .replaceAll("=", "");

// ---- What the key system can do

const NEEDS = ["required", "optional", "not-allowed"];
const SESSIONS = ["temporary", "persistent-license"];
const FORMATS = ["cenc", "keyids", "webm"];

const choice = (value, values, type, text) =>
  value === undefined || values.includes(`${value}`)
    ? value && `${value}`
    : refuse(
        text(`The provided value '${value}' is not a valid enum value of type ${type}.`)
      );

/** Reads the configuration VALUE as the standard's dictionary. */
function read(value, text) {
  const given = dictionary(value, "configuration");
  const capabilities = (list) =>
    Array.from(list ?? [], (one) => {
      const {
        contentType = "",
        encryptionScheme = null,
        robustness = ""
      } = dictionary(one, "capability");
      return {
        contentType: `${contentType}`,
        encryptionScheme: encryptionScheme === null ? null : `${encryptionScheme}`,
        robustness: `${robustness}`
      };
    });
  const { audioCapabilities, distinctiveIdentifier, initDataTypes, label } = given;
  const { persistentState, sessionTypes, videoCapabilities } = given;
  return {
    audioCapabilities: capabilities(audioCapabilities),
    distinctiveIdentifier:
      choice(distinctiveIdentifier, NEEDS, "MediaKeysRequirement", text) ?? "optional",
    initDataTypes: Array.from(initDataTypes ?? [], String),
    label: label === undefined ? "" : `${label}`,
    persistentState:
      choice(persistentState, NEEDS, "MediaKeysRequirement", text) ?? "optional",
    sessionTypes: sessionTypes && Array.from(sessionTypes, String),
    videoCapabilities: capabilities(videoCapabilities)
  };
}

/** What of the configuration ASKED there is, or undefined if it will not do. */
function match(asked) {
  const player = document.createElement("video");
  const supported = (kind) => (one) =>
    one.contentType.trim().toLowerCase().startsWith(`${kind}/webm`) &&
    player.canPlayType(one.contentType) === "probably" &&
    one.robustness === "" &&
    [null, "cenc", "cbcs", "cbcs-1-9"].includes(one.encryptionScheme);
  const audio = asked.audioCapabilities.filter(supported("audio"));
  const video = asked.videoCapabilities.filter(supported("video"));
  const formats = asked.initDataTypes.filter((type) => FORMATS.includes(type));
  const sessions = asked.sessionTypes ?? ["temporary"];
  if (
    (asked.initDataTypes.length && !formats.length) ||
    asked.distinctiveIdentifier === "required" ||
    asked.persistentState === "required" ||
    sessions.some((type) => type !== "temporary") ||
    (asked.audioCapabilities.length && !audio.length) ||
    (asked.videoCapabilities.length && !video.length) ||
    !(audio.length || video.length)
  ) {
    return undefined;
  }
  return {
    audioCapabilities: audio,
    distinctiveIdentifier: "not-allowed",
    initDataTypes: formats,
    label: asked.label,
    persistentState: "not-allowed",
    sessionTypes: sessions,
    videoCapabilities: video
  };
}

const access = (configuration) =>
  make(MediaKeySystemAccess, {
    kind: "media key access",
    configuration,
    keySystem: SYSTEM
  });

function requestMediaKeySystemAccess(system, configurations) {
  const on = "Navigator";
  const method = "requestMediaKeySystemAccess";
  const text = (message) => sentence(method, on, message);
  const given = arguments.length;
  return attempt(() => {
    need(given, 2, method, on);
    const name = `${system}`;
    const wanted = Array.from(configurations, (one) => read(one, text));
    if (!name) {
      refuse(text("The keySystem parameter is empty."));
    }
    if (!wanted.length) {
      refuse(text("The supportedConfigurations parameter is empty."));
    }
    if (name === SYSTEM) {
      for (const one of wanted) {
        const found = match(one);
        if (found) {
          return access(found);
        }
      }
    }
    return wrong(
      "NotSupportedError",
      "Unsupported keySystem or supportedConfigurations."
    );
  });
}

class MediaKeySystemAccess {
  constructor() {
    refuse("Failed to construct 'MediaKeySystemAccess': Illegal constructor");
  }
  get keySystem() {
    return own(this, "media key access").keySystem;
  }
  getConfiguration() {
    return structuredClone(own(this, "media key access").configuration);
  }
  createMediaKeys() {
    return attempt(() => {
      own(this, "media key access");
      return make(MediaKeys, { kind: "media keys", element: undefined, sessions: [] });
    });
  }
}

// ---- Keys

class MediaKeys {
  constructor() {
    refuse("Failed to construct 'MediaKeys': Illegal constructor");
  }
  createSession(type = "temporary") {
    const keys = own(this, "media keys");
    const text = (message) => sentence("createSession", "MediaKeys", message);
    if (choice(type, SESSIONS, "MediaKeySessionType", text) !== "temporary") {
      wrong("NotSupportedError", text("Unsupported session type."));
    }
    const session = {
      kind: "media key session",
      closed: deferred(),
      expiration: NaN,
      found: new Map(), // from the name of a key to the key and how it is
      keys,
      live: false,
      sessionId: "",
      used: false
    };
    session.keyStatuses = make(MediaKeyStatusMap, {
      kind: "media key statuses",
      found: session.found
    });
    keys.sessions.push(session);
    return create(MediaKeySession, session);
  }
  setServerCertificate(certificate) {
    const given = arguments.length;
    return attempt(() => {
      own(this, "media keys");
      need(given, 1, "setServerCertificate", "MediaKeys");
      if (!view(certificate, "setServerCertificate", "MediaKeys").length) {
        refuse(
          sentence(
            "setServerCertificate",
            "MediaKeys",
            "The serverCertificate parameter is empty."
          )
        );
      }
      return false;
    });
  }
  getStatusForPolicy(policy) {
    return attempt(() => {
      own(this, "media keys");
      const { minHdcpVersion = "" } = dictionary(policy, "policy");
      if (!/^(1\.[0-4]|2\.[0-3])?$/.test(`${minHdcpVersion}`)) {
        refuse(sentence("getStatusForPolicy", "MediaKeys", "Invalid HDCP version"));
      }
      return "usable";
    });
  }
}

/** The state of a session that works, for METHOD. */
function working(object, method) {
  const session = own(object, "media key session");
  const text = (message) => sentence(method, "MediaKeySession", message);
  if (session.over) {
    wrong("InvalidStateError", text("The session is already closed."));
  }
  if (!session.live) {
    wrong("InvalidStateError", text("The session is not callable."));
  }
  return session;
}

/** The names of the keys that the DATA of the format TYPE asks for. */
function wanted(type, data, text) {
  if (type === "webm") {
    if (data.length > 512) {
      refuse(text("Initialization data for WebM is too long."));
    }
    return [data];
  }
  if (type === "keyids") {
    let request;
    const json = new TextDecoder().decode(data);
    try {
      request = JSON.parse(json);
    } catch {
      refuse(
        text(
          `Not valid JSON: ${json.replace(
            /[^ -~]/g,
            (part) => `\\u${part.charCodeAt(0).toString(16).padStart(4, "0")}`
          )}`
        )
      );
    }
    if (!Array.isArray(request?.kids)) {
      refuse(text("Missing 'kids' parameter or not a list"));
    }
    return request.kids.map((kid, i) => {
      const name = decode(kid);
      if (!name) {
        refuse(text(`'kids'[${i}] is not valid base64url encoded. Value: ${kid}`));
      }
      if (!name.length || name.length > 512) {
        refuse(text("Incorrect key size."));
      }
      return name;
    });
  }
  const names = [];
  const bytes = new DataView(data.buffer);
  for (let at = 0; at < data.length;) {
    const size = at + 32 <= data.length ? bytes.getUint32(at) : 0;
    if (
      size < 32 ||
      at + size > data.length ||
      bytes.getUint32(at + 4) !== 0x70737368
    ) {
      refuse(text("Initialization data for CENC is incorrect."));
    }
    if (data[at + 8] === 1 && hex(data.subarray(at + 12, at + 28)) === COMMON) {
      for (let i = 0; i < bytes.getUint32(at + 28); i++) {
        names.push(data.slice(at + 32 + 16 * i, at + 48 + 16 * i));
      }
    }
    at += size;
  }
  return names;
}

const say = (session) =>
  task(() => dispatch(session.self, new Event("keystatuseschange")));

/** The media of the element that has the keys can go on now. */
function tell({ element }) {
  if (element) {
    host("media unlock", element);
  }
}

class MediaKeySession extends Hidden {
  get sessionId() {
    return own(this, "media key session").sessionId;
  }
  get expiration() {
    return own(this, "media key session").expiration;
  }
  get closed() {
    return own(this, "media key session").closed.promise;
  }
  get keyStatuses() {
    return own(this, "media key session").keyStatuses;
  }
  generateRequest(type, data) {
    const given = arguments.length;
    return attempt(() => {
      const session = own(this, "media key session");
      const text = (message) => sentence("generateRequest", "MediaKeySession", message);
      need(given, 2, "generateRequest", "MediaKeySession");
      const format = `${type}`;
      const bytes = view(data, "generateRequest", "MediaKeySession", 2);
      if (session.over) {
        wrong("InvalidStateError", text("The session is already closed."));
      }
      if (session.used) {
        wrong("InvalidStateError", text("The session is already initialized."));
      }
      session.used = true;
      if (!format) {
        refuse(text("The initDataType parameter is empty."));
      }
      if (!bytes.length) {
        refuse(text("The initData parameter is empty."));
      }
      if (!FORMATS.includes(format)) {
        wrong(
          "NotSupportedError",
          text(`The initialization data type '${format}' is not supported.`)
        );
      }
      const kids = wanted(format, bytes, text).map(encode);
      const message = new TextEncoder().encode(
        JSON.stringify({ kids, type: "temporary" })
      ).buffer;
      session.live = true;
      session.sessionId = hex(crypto.getRandomValues(new Uint8Array(16))).toUpperCase();
      task(() =>
        dispatch(
          this,
          new MediaKeyMessageEvent("message", {
            message,
            messageType: "license-request"
          })
        )
      );
      return undefined;
    });
  }
  load(id) {
    const given = arguments.length;
    return attempt(() => {
      const session = own(this, "media key session");
      const text = (message) => sentence("load", "MediaKeySession", message);
      need(given, 1, "load", "MediaKeySession");
      if (session.over) {
        wrong("InvalidStateError", text("The session is already closed."));
      }
      if (session.used) {
        wrong("InvalidStateError", text("The session is already initialized."));
      }
      session.used = true;
      return refuse(
        text(
          `${id}`
            ? "The session type is not persistent."
            : "The sessionId parameter is empty."
        )
      );
    });
  }
  update(response) {
    const given = arguments.length;
    return attempt(() => {
      const session = own(this, "media key session");
      const text = (message) => sentence("update", "MediaKeySession", message);
      need(given, 1, "update", "MediaKeySession");
      const data = view(response, "update", "MediaKeySession");
      working(this, "update");
      if (!data.length) {
        refuse(text("The response parameter is empty."));
      }
      let license;
      try {
        license = JSON.parse(new TextDecoder().decode(data));
      } catch {
        refuse(text("Invalid response."));
      }
      const { keys, type = "temporary" } = license ?? {};
      if (!Array.isArray(keys) || !keys.length || !SESSIONS.includes(type)) {
        refuse(text("Invalid response."));
      }
      const found = keys.map((key) => {
        const [name, value] = [decode(key?.kid), decode(key?.k)];
        return key?.kty === "oct" && name?.length && value?.length
          ? [hex(name), value]
          : refuse(text("Invalid response."));
      });
      if (found.some(([, value]) => value.length !== 16)) {
        refuse(text("Invalid key length."));
      }
      for (const [name, value] of found) {
        session.found.set(name, { status: "usable", value });
      }
      say(session);
      tell(session.keys);
      return undefined;
    });
  }
  remove() {
    return attempt(() => {
      const session = working(this, "remove");
      for (const key of session.found.values()) {
        key.status = "released";
        key.value = undefined;
      }
      say(session);
      return undefined;
    });
  }
  close() {
    return attempt(() => {
      const known = own(this, "media key session");
      if (known.over) {
        return undefined;
      }
      const session = working(this, "close");
      session.over = true;
      session.live = false;
      session.found.clear();
      say(session);
      session.closed.resolve("closed-by-application");
      session.keys.sessions.splice(session.keys.sessions.indexOf(session), 1);
      return undefined;
    });
  }
}
handlers(MediaKeySession, "keystatuseschange", "message");

/** The names of the keys in MAP with how they are, in the order of the names. */
const sorted = (map) =>
  [...own(map, "media key statuses").found].sort(([a], [b]) => (a < b ? -1 : 1));

const Iterators = Object.create(
  Object.getPrototypeOf(Object.getPrototypeOf([][Symbol.iterator]())),
  {
    [Symbol.toStringTag]: { value: "MediaKeyStatusMap Iterator", configurable: true }
  }
);
Object.defineProperty(Iterators, "next", {
  value: function next() {
    const walk = own(this, "media key iterator");
    const entry = sorted(walk.map)[walk.at++];
    return entry
      ? { value: walk.pick(unhex(entry[0]).buffer, entry[1].status), done: false }
      : { value: undefined, done: true };
  },
  configurable: true,
  enumerable: true,
  writable: true
});
function iterate(map, pick) {
  own(map, "media key statuses");
  const walk = Object.create(Iterators);
  states.set(walk, { kind: "media key iterator", at: 0, map, pick });
  return walk;
}

class MediaKeyStatusMap {
  constructor() {
    refuse("Failed to construct 'MediaKeyStatusMap': Illegal constructor");
  }
  get size() {
    return own(this, "media key statuses").found.size;
  }
  get(name) {
    const { found } = own(this, "media key statuses");
    need(arguments.length, 1, "get", "MediaKeyStatusMap");
    return found.get(hex(view(name, "get", "MediaKeyStatusMap")))?.status;
  }
  has(name) {
    const { found } = own(this, "media key statuses");
    need(arguments.length, 1, "has", "MediaKeyStatusMap");
    return found.has(hex(view(name, "has", "MediaKeyStatusMap")));
  }
  entries() {
    return iterate(this, (name, status) => [name, status]);
  }
  forEach(callback, receiver) {
    own(this, "media key statuses");
    if (typeof callback !== "function") {
      refuse(
        sentence(
          "forEach",
          "MediaKeyStatusMap",
          "parameter 1 is not of type 'Function'."
        )
      );
    }
    for (const [name, status] of this.entries()) {
      callback.call(receiver, status, name, this);
    }
  }
  keys() {
    return iterate(this, (name) => name);
  }
  values() {
    return iterate(this, (_, status) => status);
  }
}
Object.defineProperty(MediaKeyStatusMap.prototype, Symbol.iterator, {
  value: MediaKeyStatusMap.prototype.entries,
  configurable: true,
  writable: true
});

const MESSAGES = [
  "license-request",
  "license-renewal",
  "license-release",
  "individualization-request"
];
class MediaKeyMessageEvent extends Event {
  constructor(type, init) {
    const text = (message) => `Failed to construct 'MediaKeyMessageEvent': ${message}`;
    if (arguments.length < 2) {
      refuse(text(`2 arguments required, but only ${arguments.length} present.`));
    }
    super(type, init);
    const { message, messageType } = dictionary(init, "parameter 2");
    const property = (name, problem) =>
      text(
        `Failed to read the '${name}' property from 'MediaKeyMessageEventInit': ${problem}`
      );
    for (const [name, value] of Object.entries({ message, messageType })) {
      if (value === undefined) {
        refuse(property(name, "Required member is undefined."));
      }
    }
    if (!(message instanceof ArrayBuffer)) {
      refuse(property("message", "Failed to convert value to 'ArrayBuffer'."));
    }
    choice(messageType, MESSAGES, "MediaKeyMessageType", (problem) =>
      property("messageType", problem)
    );
    states.set(this, {
      kind: "media key message",
      message,
      messageType: `${messageType}`
    });
  }
}
readable(MediaKeyMessageEvent, "media key message", "message", "messageType");

// ---- The elements

/** Gives ELEMENT the KEYS that decrypt its media, or none. */
function setMediaKeys(element, keys, given) {
  const text = (message) => sentence("setMediaKeys", "HTMLMediaElement", message);
  return attempt(() => {
    if (!given) {
      refuse(text("1 argument required, but only 0 present."));
    }
    if (
      keys !== null &&
      keys !== undefined &&
      states.get(keys)?.kind !== "media keys"
    ) {
      refuse(text("parameter 1 is not of type 'MediaKeys'."));
    }
    const before = host("media", element, "mediaKeys") ?? null;
    const next = keys ?? null;
    if (before === next) {
      return undefined;
    }
    const state = next && states.get(next);
    if (state?.element && state.element !== element) {
      wrong(
        "QuotaExceededError",
        "The MediaKeys object is already in use by another media element."
      );
    }
    if (before) {
      states.get(before).element = undefined;
    }
    host("media", element, "mediaKeys", next);
    if (state) {
      state.element = element;
      tell(state);
    }
    return undefined;
  });
}

return web({
  _clearKey: { access, match, read, system: SYSTEM },
  _requestMediaKeySystemAccess: requestMediaKeySystemAccess,
  _setMediaKeys: setMediaKeys,
  MediaKeyMessageEvent,
  MediaKeySession,
  MediaKeyStatusMap,
  MediaKeySystemAccess,
  MediaKeys
});
