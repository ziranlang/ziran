import type { ZxProgram } from "../../zx/format.ts";

/** The resource and live-image providers use the same little-endian RGBA layout. */
export function rgbaPixels(bytes: Uint8Array) {
  if (bytes.length < 8) {
    throw Error("invalid RGBA image");
  }
  const header = new DataView(bytes.buffer, bytes.byteOffset, 8);
  const width = header.getUint32(0, true),
    height = header.getUint32(4, true);
  if (
    !width ||
    !height ||
    width > 16384 ||
    height > 16384 ||
    width * height > 16777216 ||
    bytes.length !== 8 + width * height * 4
  ) {
    throw Error("invalid RGBA image dimensions");
  }
  return { width, height, pixels: bytes.subarray(8) };
}

export function rgbaCanvas(
  bytes: Uint8Array,
  canvas = document.createElement("canvas")
) {
  const { width, height, pixels } = rgbaPixels(bytes);
  if (canvas.width !== width) {
    canvas.width = width;
  }
  if (canvas.height !== height) {
    canvas.height = height;
  }
  const context = canvas.getContext("2d");
  if (!context) {
    throw Error("canvas rendering is unavailable");
  }
  const rgba = new Uint8ClampedArray(
    pixels.buffer as ArrayBuffer,
    pixels.byteOffset,
    pixels.length
  );
  context.putImageData(new ImageData(rgba, width, height), 0, 0);
  return canvas;
}

/** Each atlas has one decoded image. Canvas crops use the same coordinates as
 * XRender and Android, without creating a separate resource for each icon. */
export function imagePainter(
  program: ZxProgram,
  ready: () => void,
  lookup?: (id: number) => ImageBitmap | undefined,
  rgba?: (id: number, target?: HTMLCanvasElement) => HTMLCanvasElement | undefined
) {
  const images = new Map<number, HTMLImageElement | HTMLCanvasElement>();
  const painted = new WeakMap<HTMLCanvasElement, string>();
  type ImageSource = HTMLImageElement | ImageBitmap | HTMLCanvasElement;
  const masks = new WeakMap<ImageSource, Map<string, string>>();
  function unmask(canvas: HTMLCanvasElement) {
    for (const name of [
      "background-color",
      "mask-image",
      "mask-size",
      "mask-repeat",
      "-webkit-mask-image",
      "-webkit-mask-size",
      "-webkit-mask-repeat"
    ]) {
      canvas.style.removeProperty(name);
    }
  }
  function mask(canvas: HTMLCanvasElement, url: string) {
    const image = `url("${url}")`;
    const values: [string, string][] = [
      ["background-color", "currentColor"],
      ["mask-image", image],
      ["mask-size", "100% 100%"],
      ["mask-repeat", "no-repeat"],
      ["-webkit-mask-image", image],
      ["-webkit-mask-size", "100% 100%"],
      ["-webkit-mask-repeat", "no-repeat"]
    ];
    for (const [name, value] of values) {
      if (canvas.style.getPropertyValue(name) !== value) {
        canvas.style.setProperty(name, value);
      }
    }
  }
  function maskUrl(
    image: ImageSource,
    sx: number,
    sy: number,
    sw: number,
    sh: number
  ): string {
    let crops = masks.get(image);
    if (!crops) {
      crops = new Map();
      masks.set(image, crops);
    }
    const key = `${sx},${sy},${sw},${sh}`;
    let url = crops.get(key);
    if (url === undefined) {
      const shape = document.createElement("canvas");
      shape.width = sw;
      shape.height = sh;
      const context = shape.getContext("2d");
      if (!context) {
        throw Error("canvas rendering is unavailable");
      }
      context.drawImage(image, sx, sy, sw, sh, 0, 0, sw, sh);
      url = shape.toDataURL("image/png");
      crops.set(key, url);
    }
    return url;
  }
  function imported(index: number): HTMLImageElement | HTMLCanvasElement {
    const cached = images.get(index);
    if (cached) {
      return cached;
    }
    const resource = Number.isInteger(index) && program.resources?.[index];
    if (resource && resource.mime === "image/x-ziran-rgba") {
      const canvas = rgbaCanvas(resource.bytes);
      images.set(index, canvas);
      return canvas;
    }
    if (
      !resource ||
      !["image/png", "image/webp", "image/avif"].includes(resource.mime)
    ) {
      throw Error("img src must be a PNG, WebP, AVIF or RGBA resource");
    }
    const image = new Image();
    images.set(index, image);
    const url = URL.createObjectURL(
      new Blob([Uint8Array.from(resource.bytes)], { type: resource.mime })
    );
    image.onload = () => {
      URL.revokeObjectURL(url);
      ready();
    };
    image.onerror = () => {
      URL.revokeObjectURL(url);
      throw Error("cannot decode image resource");
    };
    image.src = url;
    return image;
  }

  return (canvas: HTMLCanvasElement, props, evaluate) => {
    const source = evaluate(props.src);
    const handle = source?.__ziranImage;
    const dynamic = Number.isInteger(handle) && handle > 0 && handle <= 2147483647;
    const index = dynamic ? -handle : source?.__ziranResource;
    const raw = dynamic && source.mime === "image/x-ziran-rgba";
    // Uncropped, untinted live frames can go straight from the provider into
    // the displayed canvas. Never put this mutable surface in the atlas cache.
    const direct =
      raw &&
      props.imageColor === undefined &&
      props.imageBlur === undefined &&
      props.srcX === undefined &&
      props.srcY === undefined &&
      props.srcWidth === undefined &&
      props.srcHeight === undefined;
    if (direct && painted.get(canvas) === String(handle)) {
      return;
    }
    const image = raw
      ? rgba?.(handle, direct ? canvas : undefined)
      : dynamic
        ? lookup?.(handle)
        : imported(index);
    if (image === canvas) {
      if (canvas.style.maskImage) {
        unmask(canvas);
      }
      painted.set(canvas, String(handle));
      return;
    }
    if (!image) {
      painted.delete(canvas);
      unmask(canvas);
      canvas.width = 0;
      canvas.height = 0;
      return;
    }
    const width = image instanceof HTMLImageElement ? image.naturalWidth : image.width;
    const height =
      image instanceof HTMLImageElement ? image.naturalHeight : image.height;
    const crop = ["srcX", "srcY", "srcWidth", "srcHeight"].map(
      (name) => evaluate(props[name]) ?? 0
    );
    if (crop.some((value) => !Number.isInteger(value) || value < 0 || value > 32767)) {
      throw Error("invalid image source rectangle");
    }
    if ((image instanceof HTMLImageElement && !image.complete) || !width || !height) {
      return;
    }
    const [sx, sy] = crop,
      sw = crop[2] || width,
      sh = crop[3] || height;
    if (width > 16384 || height > 16384 || width * height > 16777216) {
      throw Error("image dimensions exceed the 64 MiB decoded image limit");
    }
    if (sx + sw > width || sy + sh > height) {
      throw Error("source rectangle exceeds image");
    }
    const color = evaluate(props.imageColor);
    const current = typeof color === "string" && color.toLowerCase() === "currentcolor";
    if (
      color !== undefined &&
      !current &&
      (typeof color !== "string" || !/^#(?:[0-9a-f]{3}|[0-9a-f]{6})$/i.test(color))
    ) {
      throw Error("invalid image color");
    }
    if (current) {
      mask(canvas, maskUrl(image, sx, sy, sw, sh));
    } else {
      unmask(canvas);
    }
    // Two means over 2 * radius + 1 pixels, as other hosts have, spread a pixel this far.
    const radius = Math.floor(
      Math.floor((evaluate(props.imageBlur) ?? 0) * devicePixelRatio) / 2
    );
    const blur = Math.sqrt((2 * ((2 * radius + 1) ** 2 - 1)) / 12);
    const signature = JSON.stringify([
      index,
      raw,
      sx,
      sy,
      sw,
      sh,
      current ? "current" : color,
      blur
    ]);
    if (
      painted.get(canvas) === signature &&
      canvas.width === sw &&
      canvas.height === sh
    ) {
      return;
    }
    if (canvas.width !== sw) {
      canvas.width = sw;
    }
    if (canvas.height !== sh) {
      canvas.height = sh;
    }
    const context = canvas.getContext("2d");
    if (!context) {
      throw Error("canvas rendering is unavailable");
    }
    context.clearRect(0, 0, sw, sh);
    if (current) {
      painted.set(canvas, signature);
      return;
    }
    if (blur) {
      context.filter = `blur(${blur}px)`;
    }
    context.drawImage(image, sx, sy, sw, sh, 0, 0, sw, sh);
    context.filter = "none";
    if (color !== undefined) {
      context.save();
      context.globalCompositeOperation = "source-in";
      context.fillStyle = color;
      context.fillRect(0, 0, sw, sh);
      context.restore();
    }
    painted.set(canvas, signature);
  };
}
