// What a page can ask of the device: permissions, the location, notifications, the media
// session, the screen, the clipboard and the badge of the app. An app has no permission for
// the location and for notifications, and a page cannot ask for one.
const refuse = (message) => {
  throw new TypeError(message);
};
const oneOf = (value, values, type) => {
  const text = String(value);
  return values.includes(text)
    ? text
    : refuse(`The provided value '${text}' is not a valid enum value of type ${type}.`);
};
const need = (count, wanted) => {
  if (count < wanted) {
    refuse(
      `${wanted} argument${wanted > 1 ? "s" : ""} required, but only ${count} present.`
    );
  }
};
const needFunction = (value) => {
  if (typeof value !== "function") {
    refuse("The callback is not a function.");
  }
};
const finite = (value, name) => {
  const number = Number(value);
  return Number.isFinite(number) ? number : refuse(`The ${name} is not finite.`);
};

// ---- Permissions

const GRANTED = ["clipboard-write", "screen-wake-lock"];
const PERMISSIONS = [
  "accelerometer",
  "background-sync",
  "camera",
  "clipboard-read",
  "geolocation",
  "gyroscope",
  "magnetometer",
  "microphone",
  "midi",
  "notifications",
  "payment-handler",
  "persistent-storage",
  "push",
  "storage-access",
  "window-management",
  ...GRANTED
];

class Permissions {
  constructor() {
    refuse("Illegal constructor");
  }
  query(descriptor) {
    return attempt(() => {
      own(this, "permissions");
      const given = dictionary(descriptor, "parameter 1");
      const name = oneOf(given.name, PERMISSIONS, "PermissionName");
      const state =
        GRANTED.includes(name) && host("policy", name) ? "granted" : "denied";
      return create(PermissionStatus, { kind: "permission", name, state });
    });
  }
}

class PermissionStatus extends Hidden {}
readable(PermissionStatus, "permission", "name", "state");
handlers(PermissionStatus, "change");

// ---- Location

const DENIED = { PERMISSION_DENIED: 1, POSITION_UNAVAILABLE: 2, TIMEOUT: 3 };

class Geolocation {
  constructor() {
    refuse("Illegal constructor");
  }
  getCurrentPosition(success, error = null, options = undefined) {
    locate(own(this, "geolocation"), arguments.length, success, error, options);
  }
  watchPosition(success, error = null, options = undefined) {
    return locate(own(this, "geolocation"), arguments.length, success, error, options);
  }
  clearWatch(id) {
    own(this, "geolocation").watches.delete(Number(id));
  }
}

function locate(state, count, success, failure, options) {
  need(count, 1);
  needFunction(success);
  if (failure !== null) {
    needFunction(failure);
  }
  const {
    enableHighAccuracy,
    maximumAge = 0,
    timeout = Infinity
  } = dictionary(options, "options");
  void [Boolean(enableHighAccuracy), Number(maximumAge), Number(timeout)];
  const id = ++state.last;
  state.watches.add(id);
  task(() => {
    if (state.watches.delete(id) && failure) {
      const message = "User denied Geolocation";
      failure(
        make(GeolocationPositionError, { kind: "position error", code: 1, message })
      );
    }
  });
  return id;
}

class GeolocationPositionError {
  constructor() {
    refuse("Illegal constructor");
  }
}
readable(GeolocationPositionError, "position error", "code", "message");
constants(GeolocationPositionError, DENIED);

const listed = (Class, kind, ...names) => {
  readable(Class, kind, ...names);
  Object.defineProperty(Class.prototype, "toJSON", {
    value: {
      toJSON() {
        const state = own(this, kind);
        return Object.fromEntries(names.map((name) => [name, state[name]]));
      }
    }.toJSON,
    configurable: true,
    writable: true
  });
};

class GeolocationPosition {
  constructor() {
    refuse("Illegal constructor");
  }
}
listed(GeolocationPosition, "position", "coords", "timestamp");

class GeolocationCoordinates {
  constructor() {
    refuse("Illegal constructor");
  }
}
listed(
  GeolocationCoordinates,
  "coordinates",
  "accuracy",
  "latitude",
  "longitude",
  "altitude",
  "altitudeAccuracy",
  "heading",
  "speed"
);

// ---- Notifications

const address = (value) => {
  try {
    return new URL(String(value), document.baseURI).href;
  } catch {
    return "";
  }
};

class Notification extends EventTarget {
  constructor(title, options) {
    need(arguments.length, 1);
    super();
    const {
      actions = [],
      badge,
      body = "",
      data = null,
      dir = "auto",
      icon,
      image,
      lang = "",
      renotify = false,
      requireInteraction = false,
      silent = null,
      tag = "",
      timestamp = Date.now(),
      vibrate
    } = dictionary(options, "parameter 2");
    if ([...actions].length) {
      refuse("Actions are only supported for persistent notifications.");
    }
    if (renotify && String(tag) === "") {
      refuse("Notifications which set the renotify flag must specify a non-empty tag.");
    }
    if (silent && vibrate !== undefined) {
      refuse("Silent notifications must not specify vibration patterns.");
    }
    states.set(this, {
      kind: "notification",
      title: String(title),
      actions: Object.freeze([]),
      badge: badge === undefined ? "" : address(badge),
      body: String(body),
      data: structuredClone(data),
      dir: oneOf(dir, ["auto", "ltr", "rtl"], "NotificationDirection"),
      icon: icon === undefined ? "" : address(icon),
      image: image === undefined ? "" : address(image),
      lang: String(lang),
      renotify: Boolean(renotify),
      requireInteraction: Boolean(requireInteraction),
      silent: silent === null ? null : Boolean(silent),
      tag: String(tag),
      timestamp: Number(timestamp),
      vibrate: Object.freeze(vibrate === undefined ? [] : [vibrate].flat().map(Number))
    });
    task(() => dispatch(this, new Event("error")));
  }
  close() {
    own(this, "notification");
  }
  static get permission() {
    return "denied";
  }
  static get maxActions() {
    return 0;
  }
  static requestPermission(callback) {
    return attempt(() => {
      if (callback !== undefined) {
        needFunction(callback);
        task(() => callback("denied"));
      }
      return "denied";
    });
  }
}
readable(
  Notification,
  "notification",
  "title",
  "actions",
  "badge",
  "body",
  "data",
  "dir",
  "icon",
  "image",
  "lang",
  "renotify",
  "requireInteraction",
  "silent",
  "tag",
  "timestamp",
  "vibrate"
);
handlers(Notification, "click", "close", "error", "show");

// ---- The media session

const pictures = (list) =>
  Object.freeze(
    [...list].map((picture) => {
      const { sizes = "", src, type = "" } = dictionary(picture, "image");
      if (src === undefined) {
        refuse("Required member src is undefined.");
      }
      const link = address(src);
      if (!link) {
        refuse(`'${src}' can't be resolved to a valid URL.`);
      }
      return Object.freeze({ sizes: String(sizes), src: link, type: String(type) });
    })
  );

class MediaMetadata {
  constructor(init) {
    const {
      album = "",
      artist = "",
      artwork = [],
      title = ""
    } = dictionary(init, "parameter 1");
    states.set(this, {
      kind: "metadata",
      album: String(album),
      artist: String(artist),
      artwork: pictures(artwork),
      title: String(title)
    });
  }
  get artwork() {
    return own(this, "metadata").artwork;
  }
  set artwork(value) {
    own(this, "metadata").artwork = pictures(value);
  }
}
for (const name of ["title", "artist", "album"]) {
  Object.defineProperty(MediaMetadata.prototype, name, {
    get() {
      return own(this, "metadata")[name];
    },
    set(value) {
      own(this, "metadata")[name] = String(value);
    },
    configurable: true
  });
}

const ACTIONS = [
  "play",
  "pause",
  "previoustrack",
  "nexttrack",
  "seekbackward",
  "seekforward",
  "skipad",
  "stop",
  "seekto",
  "togglemicrophone",
  "togglecamera",
  "togglescreenshare",
  "hangup",
  "previousslide",
  "nextslide",
  "enterpictureinpicture",
  "voiceactivity"
];

class MediaSession {
  constructor() {
    refuse("Illegal constructor");
  }
  get metadata() {
    return own(this, "session").metadata;
  }
  set metadata(value) {
    const session = own(this, "session");
    if (value !== null && value !== undefined) {
      own(value, "metadata");
    }
    session.metadata = value ?? null;
  }
  get playbackState() {
    return own(this, "session").playbackState;
  }
  set playbackState(value) {
    const session = own(this, "session");
    if (["none", "paused", "playing"].includes(String(value))) {
      session.playbackState = String(value);
    }
  }
  setActionHandler(action, handler) {
    const session = own(this, "session");
    need(arguments.length, 2);
    const name = oneOf(action, ACTIONS, "MediaSessionAction");
    if (handler === null || handler === undefined) {
      session.handlers.delete(name);
    } else {
      needFunction(handler);
      session.handlers.set(name, handler);
    }
  }
  setPositionState(state) {
    own(this, "session");
    const {
      duration,
      playbackRate = 1,
      position = 0
    } = dictionary(state, "parameter 1");
    if (
      [duration, state?.playbackRate, state?.position].every(
        (part) => part === undefined
      )
    ) {
      return;
    }
    if (duration === undefined) {
      refuse("The duration must be provided.");
    }
    const length = Number(duration);
    if (Number.isNaN(length) || length < 0) {
      refuse("The provided duration cannot be NaN or less than zero.");
    }
    const place = finite(position, "position");
    if (place < 0 || place > length) {
      refuse("The provided position must be between zero and the duration.");
    }
    if (finite(playbackRate, "playback rate") === 0) {
      refuse("The provided playbackRate cannot be equal to zero.");
    }
  }
  setCameraActive() {
    own(this, "session");
    need(arguments.length, 1);
  }
  setMicrophoneActive() {
    own(this, "session");
    need(arguments.length, 1);
  }
}

// ---- The screen

/** The locks that this page holds. The engine keeps the screen on while there are any. */
const awake = new Set();

class WakeLock {
  constructor() {
    refuse("Illegal constructor");
  }
  request(type = "screen") {
    return attempt(() => {
      own(this, "wake lock");
      oneOf(type, ["screen"], "WakeLockType");
      if (!host("policy", "screen-wake-lock") || document.hidden) {
        throw new DOMException(
          "The page may not keep the screen on.",
          "NotAllowedError"
        );
      }
      if (!awake.size) {
        host("keep awake", true);
      }
      const sentinel = create(WakeLockSentinel, {
        kind: "sentinel",
        type: "screen",
        released: false
      });
      awake.add(sentinel);
      return sentinel;
    });
  }
}

class WakeLockSentinel extends Hidden {
  release() {
    return attempt(() => {
      const state = own(this, "sentinel");
      if (!state.released) {
        state.released = true;
        awake.delete(this);
        if (!awake.size) {
          host("keep awake", false);
        }
        dispatch(this, new Event("release"));
      }
    });
  }
}
readable(WakeLockSentinel, "sentinel", "released", "type");
handlers(WakeLockSentinel, "release");

// ---- The clipboard

const TYPE = /^[\w!#$&^.+-]+\/[\w!#$&^.+-]+$/;

class ClipboardItem {
  constructor(items, options) {
    need(arguments.length, 1);
    const { presentationStyle = "unspecified" } = dictionary(options, "parameter 2");
    const entries = Object.entries(dictionary(items, "parameter 1"));
    if (!entries.length) {
      refuse("Empty dictionary argument");
    }
    states.set(this, {
      kind: "clipboard item",
      entries: new Map(entries),
      types: Object.freeze(entries.map(([type]) => type)),
      presentationStyle: oneOf(
        presentationStyle,
        ["unspecified", "inline", "attachment"],
        "PresentationStyle"
      )
    });
  }
  getType(type) {
    return attempt(async () => {
      const name = String(type);
      const { entries } = own(this, "clipboard item");
      if (!entries.has(name)) {
        throw new DOMException("The type was not found", "NotFoundError");
      }
      const data = await entries.get(name);
      return data instanceof Blob ? data : new Blob([String(data)], { type: name });
    });
  }
  static supports(type) {
    const name = String(type);
    return (
      ["text/plain", "text/html", "image/png", "image/svg+xml"].includes(name) ||
      (name.startsWith("web ") && TYPE.test(name.slice(4)))
    );
  }
}
readable(ClipboardItem, "clipboard item", "presentationStyle", "types");

const locked = (clipboard) =>
  attempt(() => {
    own(clipboard, "clipboard");
    throw new DOMException("The page may not use the clipboard.", "NotAllowedError");
  });

class Clipboard extends Hidden {
  read() {
    return locked(this);
  }
  readText() {
    return locked(this);
  }
  write(data) {
    void data;
    return locked(this);
  }
  writeText(data) {
    void data;
    return locked(this);
  }
}

// ---- The login state

class NavigatorLogin {
  constructor() {
    refuse("Illegal constructor");
  }
  setStatus(status) {
    return attempt(() => {
      own(this, "login");
      oneOf(status, ["logged-in", "logged-out"], "LoginStatus");
    });
  }
}

const quietly = (check) =>
  function (...args) {
    return attempt(() => check(...args));
  };

return web({
  _mediaSession: make(MediaSession, {
    kind: "session",
    metadata: null,
    playbackState: "none",
    handlers: new Map()
  }),
  _permissions: make(Permissions, { kind: "permissions" }),
  _geolocation: make(Geolocation, { kind: "geolocation", watches: new Set(), last: 0 }),
  _wakeLock: make(WakeLock, { kind: "wake lock" }),
  _clipboard: create(Clipboard, { kind: "clipboard" }),
  _login: make(NavigatorLogin, { kind: "login" }),
  _setAppBadge: quietly((count = 0) => {
    const number = finite(count, "badge");
    if (number < 0) {
      refuse("Value is outside the 'unsigned long long' value range.");
    }
  }),
  _clearAppBadge: quietly(() => {}),
  /** Reads the pattern, if the user has used the page. A computer without a motor accepts it
   * too. */
  _vibrate(pattern) {
    const times = typeof pattern === "object" && pattern ? [...pattern] : [pattern];
    return (
      navigator.userActivation.hasBeenActive &&
      times.every((time) => Number.isInteger(Number(time) >>> 0))
    );
  },
  Clipboard,
  ClipboardItem,
  Geolocation,
  GeolocationCoordinates,
  GeolocationPosition,
  GeolocationPositionError,
  MediaMetadata,
  MediaSession,
  NavigatorLogin,
  Notification,
  Permissions,
  PermissionStatus,
  WakeLock,
  WakeLockSentinel
});
