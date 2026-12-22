addToLibrary({
  $zxPremultiply: (pixels, out) => {
    for (let i = 0; i < pixels.length; i += 4) {
      const alpha = pixels[i + 3];
      HEAPU8[out + i] = (pixels[i] * alpha + 127) / 255;
      HEAPU8[out + i + 1] = (pixels[i + 1] * alpha + 127) / 255;
      HEAPU8[out + i + 2] = (pixels[i + 2] * alpha + 127) / 255;
      HEAPU8[out + i + 3] = alpha;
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
    const left = Math.floor(-metrics.actualBoundingBoxLeft) - 1;
    const right = Math.ceil(metrics.actualBoundingBoxRight) + 1;
    const top = Math.floor(-metrics.actualBoundingBoxAscent) - 1;
    const bottom = Math.ceil(metrics.actualBoundingBoxDescent) + 1;
    HEAPF32.set(
      [
        left,
        top,
        Math.max(1, Math.ceil((right - left) * scale)),
        Math.max(1, Math.ceil((bottom - top) * scale)),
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
    context.setTransform(scale, 0, 0, scale, -left * scale, -top * scale);
    context.fillText(UTF8ToString(text), 0, 0);
    const data = context.getImageData(0, 0, width, height).data;
    for (let i = 0; i < width * height; i++) {
      HEAPU8[out + i] = data[i * 4 + 3];
    }
    Module.zxTextRasters = (Module.zxTextRasters ?? 0) + 1;
  },
  web_measure__deps: ["$UTF8ToString", "$zxContext"],
  web_measure: (font, spacing, text, height) => {
    const context = zxContext("measure");
    context.font = UTF8ToString(font);
    context.letterSpacing = spacing + "px";
    const metrics = context.measureText(UTF8ToString(text));
    return height
      ? metrics.fontBoundingBoxAscent + metrics.fontBoundingBoxDescent
      : metrics.width;
  },
  web_image_decode__deps: [
    "$UTF8ToString",
    "$zxPremultiply",
    "zx_web_gpu_image_buffer",
    "zx_web_gpu_image_ready"
  ],
  web_image_decode: (token, bytes, length, mime, edge) => {
    const data = HEAPU8.slice(bytes, bytes + length);
    const type = mime ? UTF8ToString(mime) : "";
    const blob = new Blob([data], { type });
    // Browsers do not open SVG with createImageBitmap directly.
    const open = async () => {
      if (type !== "image/svg+xml") {
        return createImageBitmap(blob);
      }
      const url = URL.createObjectURL(blob);
      try {
        const image = new Image();
        image.src = url;
        await image.decode();
        return await createImageBitmap(image);
      } finally {
        URL.revokeObjectURL(url);
      }
    };
    open()
      .then((bitmap) => {
        let width = bitmap.width;
        let height = bitmap.height;
        const natural = [width, height];
        const longest = Math.max(width, height);
        if (edge > 0 && longest > edge) {
          width = Math.max(1, Math.round((width * edge) / longest));
          height = Math.max(1, Math.round((height * edge) / longest));
        }
        const canvas = new OffscreenCanvas(width, height);
        const context = canvas.getContext("2d", { willReadFrequently: true });
        context.drawImage(bitmap, 0, 0, width, height);
        bitmap.close();
        const out = _zx_web_gpu_image_buffer(width * height * 4);
        if (!out) {
          _zx_web_gpu_image_ready(token, 0, 0, 0, 0, 0);
          return;
        }
        zxPremultiply(context.getImageData(0, 0, width, height).data, out);
        _zx_web_gpu_image_ready(token, out, width, height, natural[0], natural[1]);
      })
      .catch(() => _zx_web_gpu_image_ready(token, 0, 0, 0, 0, 0));
  },
  web_svg_draw__deps: ["$zxContext", "$zxPremultiply"],
  web_svg_draw: (data, count, width, height, scale, out) => {
    const context = zxContext("svg");
    context.canvas.width = width;
    context.canvas.height = height;
    context.setTransform(scale, 0, 0, scale, 0, 0);
    const d = HEAPF64.subarray(data >> 3, (data >> 3) + count);
    const color = (c) =>
      `rgba(${(c >>> 16) & 255},${(c >>> 8) & 255},${c & 255},${((c >>> 24) & 255) / 255})`;
    let i = 0;
    while (i < d.length) {
      const [points, fill, stroke, line, closed, ellipse, cap, join] = d.subarray(
        i,
        i + 8
      );
      i += 8;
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
      if (fill >>> 24) {
        context.fillStyle = color(fill);
        context.fill(path);
      }
      if (stroke >>> 24 && line > 0) {
        context.strokeStyle = color(stroke);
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
      canvas.style.cursor =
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
    Module.zxUiWake?.();
  },
  web_frame_end: () => {
    Module.zxUiFrameEnd?.();
  }
});
