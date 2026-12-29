addToLibrary({
  $zxPremultiply: (pixels, out) => {
    const from = new Uint32Array(pixels.buffer);
    const to = HEAPU32.subarray(out >> 2, (out >> 2) + from.length);
    // Pictures without transparency only need the copy.
    to.set(from);
    for (let i = 0; i < from.length; i++) {
      const alpha = from[i] >>> 24;
      if (alpha !== 255) {
        const at = i * 4;
        HEAPU8[out + at] = (pixels[at] * alpha + 127) / 255;
        HEAPU8[out + at + 1] = (pixels[at + 1] * alpha + 127) / 255;
        HEAPU8[out + at + 2] = (pixels[at + 2] * alpha + 127) / 255;
      }
    }
  },
  $zxContext: (name) => {
    Module.zxCanvases ??= {};
    Module.zxCanvases[name] ??= new OffscreenCanvas(1, 1).getContext("2d", {
      willReadFrequently: true
    });
    return Module.zxCanvases[name];
  },
  web_text_measure__deps: ["$UTF8ToString", "$zxContext"],
  web_text_measure: (font, spacing, scale, text, out) => {
    const context = zxContext("text");
    context.font = UTF8ToString(font);
    context.letterSpacing = spacing + "px";
    const metrics = context.measureText(UTF8ToString(text));
    const left = Math.floor(-metrics.actualBoundingBoxLeft * scale) - 1;
    const right = Math.ceil(metrics.actualBoundingBoxRight * scale) + 1;
    const top = Math.floor(-metrics.actualBoundingBoxAscent * scale) - 1;
    const bottom = Math.ceil(metrics.actualBoundingBoxDescent * scale) + 1;
    HEAPF32.set(
      [
        left,
        top,
        Math.max(1, right - left),
        Math.max(1, bottom - top),
        metrics.fontBoundingBoxAscent,
        metrics.fontBoundingBoxDescent,
        metrics.width
      ],
      out >> 2
    );
  },
  web_text_draw__deps: ["$UTF8ToString", "$zxContext"],
  web_text_draw: (font, spacing, scale, text, left, top, width, height, out) => {
    const context = zxContext("text");
    context.canvas.width = width;
    context.canvas.height = height;
    context.font = UTF8ToString(font);
    context.letterSpacing = spacing + "px";
    context.fillStyle = "#fff";
    context.textBaseline = "alphabetic";
    context.setTransform(scale, 0, 0, scale, -left, -top);
    context.fillText(UTF8ToString(text), 0, 0);
    const data = context.getImageData(0, 0, width, height).data;
    let colored = 0;
    for (let i = 0; i < width * height; i++) {
      const at = i * 4;
      HEAPU8[out + i] = data[at + 3];
      colored |= data[at + 3] && (data[at] & data[at + 1] & data[at + 2]) ^ 255;
    }
    Module.zxTextRasters = (Module.zxTextRasters ?? 0) + 1;
    return colored ? 1 : 0;
  },
  // For the line that web_text_draw has just drawn in white. What changes in black ink is
  // the coverage of the text's own color; the rest, such as emoji, keeps the colors it has.
  web_text_colors__deps: ["$UTF8ToString", "$zxContext"],
  web_text_colors: (text, width, height, mask, colors) => {
    const context = zxContext("text");
    const white = context.getImageData(0, 0, width, height).data;
    context.save();
    context.setTransform(1, 0, 0, 1, 0, 0);
    context.clearRect(0, 0, width, height);
    context.restore();
    context.fillStyle = "#000";
    context.fillText(UTF8ToString(text), 0, 0);
    const black = context.getImageData(0, 0, width, height).data;
    for (let i = 0; i < width * height; i++) {
      const at = i * 4;
      const alpha = black[at + 3];
      const covered = Math.min(
        alpha,
        Math.max(
          0,
          Math.round((white[at + 1] * white[at + 3] - black[at + 1] * alpha) / 255)
        )
      );
      HEAPU8[mask + i] = covered;
      for (let c = 0; c < 3; c++) {
        HEAPU8[colors + at + c] = Math.min(
          alpha - covered,
          Math.round((black[at + c] * alpha) / 255)
        );
      }
      HEAPU8[colors + at + 3] = alpha - covered;
    }
  },
  web_measure__deps: ["$UTF8ToString", "$zxContext"],
  web_measure: (font, spacing, text) => {
    const context = zxContext("measure");
    context.font = UTF8ToString(font);
    context.letterSpacing = spacing + "px";
    return context.measureText(UTF8ToString(text)).width;
  },
  web_font_metrics__deps: ["$UTF8ToString", "$zxContext"],
  web_font_metrics: (font, out) => {
    const context = zxContext("measure");
    context.font = UTF8ToString(font);
    const { fontBoundingBoxAscent, fontBoundingBoxDescent } = context.measureText("");
    // Only a line on the page tells which gap the font asks for between lines.
    const line = document.createElement("div");
    line.style.font = context.font;
    line.style.position = "absolute";
    line.style.visibility = "hidden";
    line.textContent = "x";
    document.body.append(line);
    HEAPF32.set(
      [fontBoundingBoxAscent, fontBoundingBoxDescent, line.offsetHeight],
      out >> 2
    );
    line.remove();
  },
  // An <img> knows its size before it is decoded, and is the only one to open SVG.
  $zxImage: async (blob) => {
    const url = URL.createObjectURL(blob);
    try {
      const image = new Image();
      await new Promise((loaded, failed) => {
        image.onload = loaded;
        image.onerror = failed;
        image.src = url;
      });
      return image;
    } finally {
      URL.revokeObjectURL(url);
    }
  },
  $zxBlob__deps: ["$UTF8ToString"],
  $zxBlob: (bytes, length, mime) => {
    // Only host-registered resources can initiate a fetch. Ordinary resource
    // bytes must be copied now, before the calling frame releases them.
    const load = Module["zxImageSource"]?.(bytes);
    if (load) {
      return load;
    }
    const blob = new Blob([HEAPU8.slice(bytes, bytes + length)], {
      type: mime ? UTF8ToString(mime) : ""
    });
    return () => blob;
  },
  web_image_measure__deps: ["$zxBlob", "$zxImage", "zx_web_gpu_image_size"],
  web_image_measure: (bytes, length, resource, mime) => {
    Promise.resolve(zxBlob(bytes, length, mime)())
      .then((blob) =>
        zxImage(blob).then(
          (image) => [image.naturalWidth, image.naturalHeight],
          // The page's security rules may forbid an <img> of the page's own data.
          async () => {
            const bitmap = await createImageBitmap(blob);
            const size = [bitmap.width, bitmap.height];
            bitmap.close();
            return size;
          }
        )
      )
      .then(
        ([width, height]) =>
          _zx_web_gpu_image_size(bytes, length, resource, width, height),
        () => _zx_web_gpu_image_size(bytes, length, resource, 0, 0)
      );
  },
  $zxPictures: { waiting: [], running: 0 },
  // The browser decodes a few pictures at a time beside the page. Those that are no longer
  // wanted when their turn comes are left out.
  $zxDecode__deps: [
    "$zxImage",
    "$zxPictures",
    "$zxPremultiply",
    "zx_web_gpu_image_wanted",
    "zx_web_gpu_image_reduce",
    "zx_web_gpu_image_buffer",
    "zx_web_gpu_image_ready"
  ],
  $zxDecode: () => {
    while (zxPictures.running < 4 && zxPictures.waiting.length) {
      const [job, load] = zxPictures.waiting.shift();
      if (!_zx_web_gpu_image_wanted(job)) {
        continue;
      }
      zxPictures.running++;
      const open = async () => {
        const blob = await load();
        const svg = blob.type === "image/svg+xml";
        const bitmap = await createImageBitmap(svg ? await zxImage(blob) : blob);
        const reduction = _zx_web_gpu_image_reduce(job, bitmap.width, bitmap.height);
        if (!reduction) {
          bitmap.close();
          return [0, 0, 0];
        }
        const width = Math.ceil(bitmap.width / reduction);
        const height = Math.ceil(bitmap.height / reduction);
        const canvas = new OffscreenCanvas(width, height);
        const context = canvas.getContext("2d", { willReadFrequently: true });
        context.imageSmoothingQuality = "medium";
        context.drawImage(bitmap, 0, 0, width, height);
        bitmap.close();
        const pixels = context.getImageData(0, 0, width, height).data;
        const out = _zx_web_gpu_image_buffer(pixels.length);
        if (out) {
          zxPremultiply(pixels, out);
        }
        return [out, width, height];
      };
      open()
        .catch(() => [0, 0, 0])
        .then(([out, width, height]) => {
          zxPictures.running--;
          _zx_web_gpu_image_ready(job, out, width, height);
          zxDecode();
        });
    }
  },
  web_image_decode__deps: ["$zxBlob", "$zxDecode", "$zxPictures"],
  web_image_decode: (job, bytes, length, mime) => {
    zxPictures.waiting.push([job, zxBlob(bytes, length, mime)]);
    // After the call: the scene that asks for the picture is still being made.
    queueMicrotask(zxDecode);
  },
  web_svg_draw__deps: ["$zxContext", "$zxPremultiply"],
  web_svg_draw: (data, count, width, height, sx, sy, out) => {
    const context = zxContext("svg");
    context.canvas.width = width;
    context.canvas.height = height;
    context.setTransform(sx, 0, 0, sy, 0, 0);
    const d = HEAPF64.subarray(data >> 3, (data >> 3) + count);
    const color = (c) =>
      `rgba(${(c >>> 16) & 255},${(c >>> 8) & 255},${c & 255},${((c >>> 24) & 255) / 255})`;
    let i = 0;
    const paint = (solid) => {
      const stops = d[i++];
      if (!stops) {
        return solid >>> 24 ? color(solid) : null;
      }
      const gradient = context.createLinearGradient(d[i++], d[i++], d[i++], d[i++]);
      for (let j = 0; j < stops; j++) {
        gradient.addColorStop(d[i++], color(d[i++]));
      }
      return gradient;
    };
    while (i < d.length) {
      const [points, fill, stroke, line, closed, ellipse, cap, join] = d.subarray(
        i,
        i + 8
      );
      i += 8;
      const fillPaint = paint(fill),
        strokePaint = paint(stroke);
      const path = new Path2D();
      if (ellipse) {
        if (points >= 2 && d[i + 3] && d[i + 4]) {
          path.ellipse(
            d[i],
            d[i + 1],
            Math.abs(d[i + 3]),
            Math.abs(d[i + 4]),
            0,
            0,
            2 * Math.PI
          );
          path.closePath();
        }
      } else {
        for (let p = 0; p < points; p++) {
          const at = i + p * 3;
          if (p === 0 || d[at + 2]) {
            path.moveTo(d[at], d[at + 1]);
          } else {
            path.lineTo(d[at], d[at + 1]);
          }
        }
        if (closed) {
          path.closePath();
        }
      }
      i += points * 3;
      if (fillPaint) {
        context.fillStyle = fillPaint;
        context.fill(path);
      }
      if (strokePaint && line > 0) {
        context.strokeStyle = strokePaint;
        context.lineWidth = line;
        context.miterLimit = 4;
        context.lineCap = ["butt", "round", "square"][cap] ?? "butt";
        context.lineJoin = ["miter", "round", "bevel"][join] ?? "miter";
        context.stroke(path);
      }
    }
    zxPremultiply(context.getImageData(0, 0, width, height).data, out);
    return 1;
  },
  web_present_window__deps: ["$UTF8ToString"],
  web_present_window: (selector, cursor, title) => {
    const canvas = document.querySelector(UTF8ToString(selector));
    if (canvas && cursor >= 0) {
      // Transparent semantic nodes sit above the canvas and inherit from the body.
      document.body.style.cursor = canvas.style.cursor =
        ["default", "pointer", "text", "col-resize", "not-allowed", "none"][cursor] ??
        "default";
    }
    if (title) {
      document.title = UTF8ToString(title);
    }
  },
  web_open_url__deps: ["$UTF8ToString"],
  web_open_url: (url) => {
    window.open(UTF8ToString(url), "_blank", "noopener");
  },
  web_clipboard_write__deps: ["$UTF8ToString"],
  web_clipboard_write: (text) => {
    navigator.clipboard
      .writeText(UTF8ToString(text))
      .catch((error) => Module.zxUiFailure?.(error));
  },
  web_clipboard_read: () => {
    navigator.clipboard
      .readText()
      .then((text) => Module.zxUiPaste?.(text))
      .catch((error) => Module.zxUiFailure?.(error));
  },
  web_dropped__deps: ["$stringToNewUTF8"],
  web_dropped: () => {
    const path = Module.zxUiDropped?.();
    return path === undefined ? 0 : stringToNewUTF8(path);
  },
  web_wake: () => {
    Module.zxUiImageWake?.();
  },
  web_frame_end: () => {
    Module.zxUiFrameEnd?.();
  }
});
