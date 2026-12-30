// navigator.mediaDevices and navigator.mediaCapabilities. The engine reads no camera, no
// microphone and no screen. It says which kinds of device there are, as a browser does
// before the user allows a page to use them, and opens none.
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};
const required = (value, name) =>
  value === undefined
    ? refuse(`Failed to read the '${name}' property: Required member is undefined.`)
    : value;

const CONSTRAINTS = [
  "aspectRatio",
  "autoGainControl",
  "channelCount",
  "deviceId",
  "displaySurface",
  "echoCancellation",
  "facingMode",
  "frameRate",
  "groupId",
  "height",
  "noiseSuppression",
  "sampleRate",
  "sampleSize",
  "width"
];

function open(devices, constraints, what) {
  return attempt(() => {
    own(devices, "media devices");
    const { audio = false, video = false } = dictionary(constraints, "parameter 1");
    if (!audio && !video) {
      refuse("At least one of audio and video must be requested");
    }
    const features = [audio && "microphone", video && "camera"].filter(Boolean);
    if (features.some((feature) => !host("policy", feature))) {
      wrong("NotAllowedError", "Permission denied");
    }
    wrong("NotFoundError", `Requested ${what} not found`);
  });
}

class MediaDevices extends Hidden {
  enumerateDevices() {
    return attempt(() => {
      own(this, "media devices");
      return host("media kinds").map((media) =>
        make(media === "audiooutput" ? MediaDeviceInfo : InputDeviceInfo, {
          kind: "media device",
          deviceId: "",
          groupId: "",
          label: "",
          media
        })
      );
    });
  }
  getSupportedConstraints() {
    own(this, "media devices");
    return Object.fromEntries(CONSTRAINTS.map((name) => [name, true]));
  }
  getUserMedia(constraints) {
    return open(this, constraints, "device");
  }
  getDisplayMedia(options) {
    return attempt(() => {
      own(this, "media devices");
      const { audio = false, video = true } = dictionary(options, "parameter 1");
      if (!video && audio) {
        wrong("NotSupportedError", "Capturing only sound is not supported.");
      }
      if (!video) {
        refuse("video must be requested");
      }
      wrong("NotAllowedError", "Permission denied");
    });
  }
}
handlers(MediaDevices, "devicechange");

class MediaDeviceInfo {
  constructor() {
    refuse("Illegal constructor");
  }
  toJSON() {
    const { deviceId, groupId, label, media } = own(this, "media device");
    return { deviceId, kind: media, label, groupId };
  }
}
readable(MediaDeviceInfo, "media device", "deviceId", "label", "groupId");
Object.defineProperty(MediaDeviceInfo.prototype, "kind", {
  get() {
    return own(this, "media device").media;
  },
  configurable: true
});

class InputDeviceInfo extends MediaDeviceInfo {
  getCapabilities() {
    return own(this, "media device") && {};
  }
}

// ---- What can be played

const TYPE =
  /^\s*(audio|video)\/[\w!#$&^.+-]+\s*(;\s*[\w-]+\s*=\s*("[^"]*"|[^\s;"]+)\s*)*$/i;

const positive = (value, name) => {
  const number = Number(value);
  return Number.isFinite(number) && number > 0
    ? number
    : refuse(`The ${name} is not valid.`);
};
const oneOf = (value, values, type) =>
  value === undefined || values.includes(String(value))
    ? value
    : refuse(
        `The provided value '${value}' is not a valid enum value of type ${type}.`
      );

function contentType(value, kind) {
  const text = String(required(value, "contentType"));
  if (
    !TYPE.test(text) ||
    !text
      .trim()
      .toLowerCase()
      .startsWith(kind + "/")
  ) {
    refuse(`The ${kind} contentType is not valid.`);
  }
  return text;
}

const readers = {
  audio(value) {
    const {
      bitrate,
      channels,
      contentType: type,
      samplerate,
      spatialRendering
    } = dictionary(value, "audio");
    void [bitrate, channels, samplerate, spatialRendering].map(
      (part) => part && Number(part)
    );
    return contentType(type, "audio");
  },
  video(value, type) {
    const {
      bitrate,
      colorGamut,
      contentType: name,
      framerate,
      hasAlphaChannel,
      hdrMetadataType,
      height,
      scalabilityMode,
      transferFunction,
      width
    } = dictionary(value, "video");
    Boolean(hasAlphaChannel);
    Number(required(bitrate, "bitrate"));
    oneOf(colorGamut, ["srgb", "p3", "rec2020"], "ColorGamut");
    const checked = contentType(name, "video");
    positive(required(framerate, "framerate"), "framerate");
    oneOf(
      hdrMetadataType,
      ["smpteSt2086", "smpteSt2094-10", "smpteSt2094-40"],
      "HdrMetadataType"
    );
    Number(required(height, "height"));
    oneOf(transferFunction, ["srgb", "pq", "hlg"], "TransferFunction");
    Number(required(width, "width"));
    if (scalabilityMode !== undefined && type !== "webrtc") {
      refuse("The scalabilityMode is only for webrtc.");
    }
    return checked;
  }
};

const NEEDS = ["required", "optional", "not-allowed"];

const LIVE = /^\s*(audio\/(opus|G722|PCMU|PCMA)|video\/(VP8|VP9))\s*(;.*)?$/i;

/** The answer to CONFIGURATION for the METHOD, whose type is one of TYPES. */
function capability(configuration, method, types, sort) {
  const text = (message) =>
    `Failed to execute '${method}' on 'MediaCapabilities': ${message}`;
  const { audio, type, video } = dictionary(configuration, "configuration");
  if (!types.includes(String(required(type, "type")))) {
    refuse(
      text(`The provided value '${type}' is not a valid enum value of type ${sort}.`)
    );
  }
  if (audio === undefined && video === undefined) {
    refuse(
      text("The configuration dictionary has neither |video| nor |audio| specified.")
    );
  }
  const wanted = [
    audio !== undefined && readers.audio(audio),
    video !== undefined && readers.video(video, type)
  ].filter(Boolean);
  const player = document.createElement("video");
  const supported = wanted.every((name) =>
    type === "webrtc"
      ? LIVE.test(name)
      : /codecs\s*=\s*("[^",]*"|[^",]*)\s*$/i.test(name) &&
        (type === "file"
          ? player.canPlayType(name) === "probably"
          : MediaSource.isTypeSupported(name))
  );
  return {
    powerEfficient: supported && video === undefined && type !== "webrtc",
    smooth: supported,
    supported
  };
}

/** The access that the configuration KEYS of a key system gives, or null. */
function keyAccess(keys, { audio, video }) {
  const given = dictionary(keys, "keySystemConfiguration");
  const { distinctiveIdentifier, initDataType, keySystem, persistentState } = given;
  const { sessionTypes } = given;
  const system = String(required(keySystem, "keySystem"));
  const capabilities = (name, media) => {
    const track = given[name];
    if (track !== undefined && !media) {
      refuse(
        `Failed to execute 'decodingInfo' on 'MediaCapabilities': The keySystemConfiguration object contains ${name === "audio" ? "an" : "a"} ${name} property but the root configuration has no ${name} configuration.`
      );
    }
    const { encryptionScheme, robustness } = dictionary(track, name);
    return media
      ? [{ contentType: media.contentType, encryptionScheme, robustness }]
      : undefined;
  };
  const clear = host("library", "_clearKey");
  const wanted = clear.read(
    {
      audioCapabilities: capabilities("audio", audio),
      distinctiveIdentifier,
      initDataTypes: initDataType === undefined ? undefined : [initDataType],
      persistentState,
      sessionTypes,
      videoCapabilities: capabilities("video", video)
    },
    String
  );
  const found = system === clear.system && clear.match(wanted);
  return found ? clear.access(found) : null;
}

class MediaCapabilities {
  constructor() {
    refuse("Illegal constructor");
  }
  decodingInfo(configuration) {
    return attempt(() => {
      own(this, "media capabilities");
      const result = capability(
        configuration,
        "decodingInfo",
        ["file", "media-source", "webrtc"],
        "MediaDecodingType"
      );
      const { keySystemConfiguration: keys, type } = configuration;
      let keySystemAccess = null;
      if (keys !== undefined) {
        if (type === "webrtc") {
          refuse("The keySystemConfiguration object cannot be set for webrtc.");
        }
        keySystemAccess = keyAccess(keys, configuration);
        if (!keySystemAccess) {
          result.supported = result.smooth = result.powerEfficient = false;
        }
      }
      return { ...result, keySystemAccess };
    });
  }
  encodingInfo(configuration) {
    return attempt(() => {
      own(this, "media capabilities");
      return capability(configuration, "encodingInfo", ["webrtc"], "MediaEncodingType");
    });
  }
}

return web({
  _mediaDevices: create(MediaDevices, { kind: "media devices" }),
  _mediaCapabilities: make(MediaCapabilities, { kind: "media capabilities" }),
  InputDeviceInfo,
  MediaCapabilities,
  MediaDeviceInfo,
  MediaDevices
});
