// The speech synthesis of the Web Speech standard. An app has no voices, so an utterance
// ends with the error that says so.
const refuse = (message) => {
  throw new TypeError(message);
};
const number = (value) => {
  const result = Math.fround(value);
  return Number.isFinite(result)
    ? result
    : refuse("The provided float value is non-finite.");
};

class SpeechSynthesisVoice {
  constructor() {
    refuse("Illegal constructor");
  }
}
readable(
  SpeechSynthesisVoice,
  "voice",
  "voiceURI",
  "name",
  "lang",
  "localService",
  "default"
);

class SpeechSynthesisUtterance extends EventTarget {
  constructor(text = "") {
    super();
    states.set(this, {
      kind: "utterance",
      self: this,
      text: String(text),
      lang: "",
      voice: null,
      volume: 1,
      rate: 1,
      pitch: 1
    });
  }
  get voice() {
    return own(this, "utterance").voice;
  }
  set voice(value) {
    const state = own(this, "utterance");
    if (value !== null && states.get(value)?.kind !== "voice") {
      refuse("The value is not of type 'SpeechSynthesisVoice'.");
    }
    state.voice = value;
  }
}
const limits = { volume: [0, 1], rate: [0.1, 10], pitch: [0, 2] };
for (const name of ["text", "lang", "volume", "rate", "pitch"]) {
  Object.defineProperty(SpeechSynthesisUtterance.prototype, name, {
    get() {
      return own(this, "utterance")[name];
    },
    set(value) {
      const state = own(this, "utterance");
      if (limits[name]) {
        const [least, most] = limits[name].map(Math.fround);
        state[name] = Math.min(Math.max(number(value), least), most);
      } else {
        state[name] = String(value);
      }
    },
    configurable: true
  });
}
handlers(
  SpeechSynthesisUtterance,
  "start",
  "end",
  "error",
  "pause",
  "resume",
  "mark",
  "boundary"
);

const ERRORS = [
  "canceled",
  "interrupted",
  "audio-busy",
  "audio-hardware",
  "network",
  "synthesis-unavailable",
  "synthesis-failed",
  "language-unavailable",
  "voice-unavailable",
  "text-too-long",
  "invalid-argument",
  "not-allowed"
];

class SpeechSynthesisEvent extends Event {
  constructor(type, init) {
    const {
      charIndex = 0,
      charLength = 0,
      elapsedTime = 0,
      name = "",
      utterance
    } = dictionary(init, "parameter 2");
    if (states.get(utterance)?.kind !== "utterance") {
      refuse("The utterance is not of type 'SpeechSynthesisUtterance'.");
    }
    super(type, init);
    states.set(this, {
      kind: "speech event",
      charIndex: Number(charIndex) >>> 0,
      charLength: Number(charLength) >>> 0,
      elapsedTime: number(elapsedTime),
      name: String(name),
      utterance
    });
  }
}
readable(
  SpeechSynthesisEvent,
  "speech event",
  "utterance",
  "charIndex",
  "charLength",
  "elapsedTime",
  "name"
);

class SpeechSynthesisErrorEvent extends SpeechSynthesisEvent {
  constructor(type, init) {
    const { error } = dictionary(init, "parameter 2");
    if (!ERRORS.includes(String(error))) {
      refuse(
        `The provided value '${error}' is not a valid enum value of type SpeechSynthesisErrorCode.`
      );
    }
    super(type, init);
    states.get(this).error = String(error);
  }
}
readable(SpeechSynthesisErrorEvent, "speech event", "error");

class SpeechSynthesis extends Hidden {
  get pending() {
    return own(this, "speech").queue.length > 0;
  }
  get speaking() {
    return own(this, "speech").current !== null;
  }
  get paused() {
    return own(this, "speech").paused;
  }
  speak(utterance) {
    const state = own(this, "speech");
    own(utterance, "utterance");
    state.queue.push(utterance);
    next(state);
  }
  cancel() {
    const state = own(this, "speech");
    const utterances = [state.current, ...state.queue.splice(0)].filter(Boolean);
    state.current = null;
    for (const utterance of utterances) {
      task(() => fail(utterance, "canceled"));
    }
  }
  pause() {
    const state = own(this, "speech");
    state.pausing = true;
    task(() => (state.paused = state.pausing));
  }
  resume() {
    const state = own(this, "speech");
    state.pausing = state.paused = false;
    next(state);
  }
  getVoices() {
    return own(this, "speech") && [];
  }
}
handlers(SpeechSynthesis, "voiceschanged");

const fail = (utterance, error) =>
  dispatch(utterance, new SpeechSynthesisErrorEvent("error", { utterance, error }));

/** Begins with the next utterance, which ends at once because there is no voice. */
function next(state) {
  if (state.paused || state.current || !state.queue.length) {
    return;
  }
  const utterance = (state.current = state.queue.shift());
  task(() => {
    if (state.current === utterance) {
      state.current = null;
      fail(utterance, "synthesis-unavailable");
      next(state);
    }
  });
}

const speechSynthesis = create(SpeechSynthesis, {
  kind: "speech",
  current: null,
  queue: [],
  paused: false,
  pausing: false
});

return web({
  speechSynthesis,
  SpeechSynthesis,
  SpeechSynthesisErrorEvent,
  SpeechSynthesisEvent,
  SpeechSynthesisUtterance,
  SpeechSynthesisVoice
});
