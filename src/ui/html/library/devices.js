// Gamepads, MIDI and push messages. The engine finds no such device and no push service,
// so the lists are empty and asking for access is refused.
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};
const illegal = () => refuse("Illegal constructor");

// ---- Gamepads

class Gamepad {
  constructor() {
    illegal();
  }
}
readable(
  Gamepad,
  "gamepad",
  "id",
  "index",
  "connected",
  "timestamp",
  "mapping",
  "axes",
  "buttons",
  "vibrationActuator"
);

class GamepadButton {
  constructor() {
    illegal();
  }
}
readable(GamepadButton, "gamepad button", "pressed", "touched", "value");

class GamepadHapticActuator {
  constructor() {
    illegal();
  }
  playEffect() {
    return attempt(() => own(this, "gamepad actuator") && "complete");
  }
  reset() {
    return attempt(() => own(this, "gamepad actuator") && "complete");
  }
}
readable(GamepadHapticActuator, "gamepad actuator", "effects");

const parts = new WeakMap();

// ---- MIDI

class MIDIPort extends Hidden {
  open() {
    return attempt(() => own(this, "midi port").self);
  }
  close() {
    return attempt(() => own(this, "midi port").self);
  }
}
readable(
  MIDIPort,
  "midi port",
  "connection",
  "id",
  "manufacturer",
  "name",
  "state",
  "type",
  "version"
);
handlers(MIDIPort, "statechange");

class MIDIInput extends MIDIPort {}
handlers(MIDIInput, "midimessage");

class MIDIOutput extends MIDIPort {
  send() {
    own(this, "midi port");
  }
  clear() {
    own(this, "midi port");
  }
}

class MIDIAccess extends Hidden {}
readable(MIDIAccess, "midi access", "inputs", "outputs", "sysexEnabled");
handlers(MIDIAccess, "statechange");

class MIDIInputMap {
  constructor() {
    illegal();
  }
}
class MIDIOutputMap {
  constructor() {
    illegal();
  }
}
for (const Class of [MIDIInputMap, MIDIOutputMap]) {
  const ports = (map) => own(map, "midi map").ports;
  const methods = {
    entries() {
      return ports(this).entries();
    },
    forEach(callback, self) {
      ports(this).forEach((port, id) => callback.call(self, port, id, this));
    },
    get(id) {
      return ports(this).get(String(id));
    },
    has(id) {
      return ports(this).has(String(id));
    },
    keys() {
      return ports(this).keys();
    },
    values() {
      return ports(this).values();
    }
  };
  for (const [name, value] of Object.entries(methods)) {
    Object.defineProperty(Class.prototype, name, {
      value,
      configurable: true,
      writable: true
    });
  }
  Object.defineProperty(Class.prototype, "size", {
    get() {
      return ports(this).size;
    },
    configurable: true
  });
  Object.defineProperty(Class.prototype, Symbol.iterator, {
    value: methods.entries,
    configurable: true,
    writable: true
  });
}

class MIDIMessageEvent extends Event {
  constructor(type, init) {
    const { data = null } = dictionary(init, "parameter 2");
    if (data !== null && !(data instanceof Uint8Array)) {
      refuse("The data is not a Uint8Array.");
    }
    super(type, init);
    parts.set(this, { data });
  }
  get data() {
    return parts.get(this).data;
  }
}

class MIDIConnectionEvent extends Event {
  constructor(type, init) {
    const { port = null } = dictionary(init, "parameter 2");
    if (port !== null) {
      own(port, "midi port");
    }
    super(type, init);
    parts.set(this, { port });
  }
  get port() {
    return parts.get(this).port;
  }
}

// ---- Push messages and service workers

class PushSubscription {
  constructor() {
    illegal();
  }
  getKey() {
    return own(this, "push subscription").key;
  }
  toJSON() {
    return own(this, "push subscription").json;
  }
  unsubscribe() {
    return attempt(() => own(this, "push subscription") && true);
  }
}
readable(
  PushSubscription,
  "push subscription",
  "endpoint",
  "expirationTime",
  "options"
);

class PushSubscriptionOptions {
  constructor() {
    illegal();
  }
}
readable(
  PushSubscriptionOptions,
  "push options",
  "userVisibleOnly",
  "applicationServerKey"
);

class PushManager {
  constructor() {
    illegal();
  }
  static get supportedContentEncodings() {
    return Object.freeze(["aes128gcm", "aesgcm"]);
  }
}

/** The page cannot run a worker of its own yet, so it has no registration. */
class ServiceWorkerContainer extends Hidden {
  get controller() {
    return own(this, "workers") && null;
  }
  get ready() {
    return own(this, "workers").ready;
  }
  register(script) {
    return attempt(() => {
      own(this, "workers");
      const url = new URL(String(script), document.baseURI);
      if (!/^https?:$/.test(url.protocol)) {
        refuse(
          `Failed to register a ServiceWorker: The URL protocol of the script ('${url}') is not supported.`
        );
      }
      wrong("NotSupportedError", "The app cannot run service workers.");
    });
  }
  getRegistration(address = "") {
    return attempt(() => {
      own(this, "workers");
      String(address);
      return undefined;
    });
  }
  getRegistrations() {
    return attempt(() => own(this, "workers") && []);
  }
  startMessages() {
    own(this, "workers");
  }
}
handlers(ServiceWorkerContainer, "controllerchange", "message", "messageerror");

class ServiceWorker extends Hidden {}
readable(ServiceWorker, "worker", "scriptURL", "state");
handlers(ServiceWorker, "statechange", "error");

class ServiceWorkerRegistration extends Hidden {}
readable(
  ServiceWorkerRegistration,
  "registration",
  "installing",
  "waiting",
  "active",
  "scope",
  "updateViaCache",
  "navigationPreload",
  "pushManager",
  "cookies"
);
handlers(ServiceWorkerRegistration, "updatefound");

return web({
  _serviceWorker: create(ServiceWorkerContainer, {
    kind: "workers",
    ready: new Promise(() => {})
  }),
  _getGamepads: () => {
    if (host("opaque")) {
      wrong("SecurityError", "The page may not use gamepads.");
    }
    return [null, null, null, null];
  },
  _requestMIDIAccess: (options) =>
    attempt(() => {
      const { sysex = false, software = false } = dictionary(options, "parameter 1");
      void [sysex, software];
      wrong("NotAllowedError", "Permission was denied.");
    }),
  Gamepad,
  GamepadButton,
  GamepadHapticActuator,
  MIDIAccess,
  MIDIConnectionEvent,
  MIDIInput,
  MIDIInputMap,
  MIDIMessageEvent,
  MIDIOutput,
  MIDIOutputMap,
  MIDIPort,
  PushManager,
  PushSubscription,
  PushSubscriptionOptions,
  ServiceWorker,
  ServiceWorkerContainer,
  ServiceWorkerRegistration
});
