// ImageCapture: single pictures of what a video track shows. No camera is in reach of a
// page, so a photo is the picture of the track in the size that the page asks for.
const LIGHTS = ["auto", "flash", "off"];
const TRACK = "image capture";

const wrong = (message, name) => {
  throw new DOMException(message, name);
};
const asked = (object, method) => {
  try {
    const state = own(object, TRACK);
    if (state.track.readyState !== "live") {
      wrong("The associated Track is in an invalid state", "InvalidStateError");
    }
    return state;
  } catch (error) {
    if (error instanceof DOMException) {
      throw error;
    }
    throw new TypeError(
      `Failed to execute '${method}' on 'ImageCapture': Illegal invocation`
    );
  }
};

/** The picture that TRACK shows now. A canvas shows its first when a script paints it. */
async function picture(track) {
  for (;;) {
    const frame = host("track frame", track, true);
    if (frame) {
      const { width, height } = track.getSettings();
      const pixels = host("pixels", frame, width, height);
      return new ImageData(new Uint8ClampedArray(pixels.buffer), width, height);
    }
    if (track.readyState !== "live") {
      wrong("The associated Track is in an invalid state", "InvalidStateError");
    }
    await new Promise((resolve) => setTimeout(resolve, 10));
  }
}

/** The members of PhotoSettings, each read once and in the order of their names. */
function readSettings(value) {
  const given = dictionary(value, "parameter 1");
  const light = given.fillLightMode;
  if (light !== undefined && !LIGHTS.includes(`${light}`)) {
    throw new TypeError(
      `Failed to execute 'takePhoto' on 'ImageCapture': Failed to read the 'fillLightMode' property from 'PhotoSettings': The provided value '${light}' is not a valid enum value of type FillLightMode.`
    );
  }
  const height = given.imageHeight;
  const width = given.imageWidth;
  void given.redEyeReduction;
  const size = (number) =>
    number === undefined ? undefined : Math.trunc(Number(number));
  return { height: size(height), light, width: size(width) };
}

class ImageCapture {
  constructor(track) {
    const start = "Failed to construct 'ImageCapture': ";
    if (!arguments.length) {
      throw new TypeError(`${start}1 argument required, but only 0 present.`);
    }
    if (!(track instanceof MediaStreamTrack)) {
      throw new TypeError(`${start}parameter 1 is not of type 'MediaStreamTrack'.`);
    }
    if (track.kind !== "video") {
      wrong(
        `${start}Cannot create an ImageCapturer from a non-video Track.`,
        "NotSupportedError"
      );
    }
    states.set(this, { kind: TRACK, track });
  }
  getPhotoCapabilities() {
    return attempt(() => {
      asked(this, "getPhotoCapabilities");
      return { redEyeReduction: "never" };
    });
  }
  getPhotoSettings() {
    return attempt(() => {
      asked(this, "getPhotoSettings");
      return { imageHeight: 0, imageWidth: 0 };
    });
  }
  grabFrame() {
    return attempt(async () =>
      createImageBitmap(await picture(asked(this, "grabFrame").track))
    );
  }
  takePhoto(photoSettings = undefined) {
    return attempt(async () => {
      const { height, light, width } = readSettings(photoSettings);
      const { track } = asked(this, "takePhoto");
      if (light === "flash") {
        wrong("setPhotoOptions failed", "UnknownError");
      }
      const shown = await picture(track);
      const canvas = document.createElement("canvas");
      canvas.width = width || shown.width;
      canvas.height = height || shown.height;
      const bitmap = await createImageBitmap(shown);
      canvas.getContext("2d").drawImage(bitmap, 0, 0, canvas.width, canvas.height);
      return new Promise((resolve) => canvas.toBlob(resolve, "image/png"));
    });
  }
}
readable(ImageCapture, TRACK, "track");

return web({
  ImageCapture
});
