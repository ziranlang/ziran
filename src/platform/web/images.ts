import type { ZxProgram } from "../../zx/format.ts";

/** Each atlas has one decoded image. Canvas crops use the same coordinates as
 * XRender and Android, without creating a separate resource for each icon. */
export function imagePainter(program: ZxProgram, ready: () => void) {
  const images = new Map<number, HTMLImageElement>();
  const painted = new WeakMap<HTMLCanvasElement, string>();
  return (canvas: HTMLCanvasElement, props, evaluate) => {
    const index = evaluate(props.src)?.__ziranResource;
    const resource = Number.isInteger(index) && program.resources?.[index];
    if (!resource || !["image/png", "image/webp"].includes(resource.mime)) {
      throw Error("img src must be an imported PNG or WebP resource");
    }
    let image = images.get(index);
    if (!image) {
      image = new Image();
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
    }
    const crop = ["srcX", "srcY", "srcWidth", "srcHeight"].map(
      (name) => evaluate(props[name]) ?? 0
    );
    if (crop.some((value) => !Number.isInteger(value) || value < 0 || value > 32767)) {
      throw Error("invalid image source rectangle");
    }
    if (!image.complete || !image.naturalWidth) {
      return;
    }
    const [sx, sy] = crop,
      sw = crop[2] || image.naturalWidth,
      sh = crop[3] || image.naturalHeight;
    if (
      image.naturalWidth > 16384 ||
      image.naturalHeight > 16384 ||
      image.naturalWidth * image.naturalHeight > 16777216
    ) {
      throw Error("image dimensions exceed the 64 MiB decoded image limit");
    }
    if (sx + sw > image.naturalWidth || sy + sh > image.naturalHeight) {
      throw Error("source rectangle exceeds image");
    }
    const color = evaluate(props.imageColor);
    if (
      color !== undefined &&
      (typeof color !== "string" || !/^#(?:[0-9a-f]{3}|[0-9a-f]{6})$/i.test(color))
    ) {
      throw Error("invalid image color");
    }
    const signature = JSON.stringify([index, sx, sy, sw, sh, color]);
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
    context.drawImage(image, sx, sy, sw, sh, 0, 0, sw, sh);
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
