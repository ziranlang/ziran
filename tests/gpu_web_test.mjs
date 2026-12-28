import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { chromium } from "playwright-core";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const emcc =
  process.env.EMCC ?? path.join(os.homedir(), "emsdk/upstream/emscripten/emcc");
const output = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-gpu-web-"));

function page() {
  return async () => {
    const counts = { calls: 0, texImage2D: 0, drawArrays: 0 };
    const raw = {};
    let viewportQueries = 0;
    const proto = WebGL2RenderingContext.prototype;
    for (const name of Object.getOwnPropertyNames(proto)) {
      const descriptor = Object.getOwnPropertyDescriptor(proto, name);
      if (name === "constructor" || typeof descriptor.value !== "function") {
        continue;
      }
      const original = descriptor.value;
      raw[name] = original;
      proto[name] = function (...args) {
        counts.calls++;
        if (name === "getParameter" && args[0] === this.VIEWPORT) {
          viewportQueries++;
        }
        if (name in counts) {
          counts[name]++;
        }
        return original.apply(this, args);
      };
    }
    const { default: load } = await import("/gpu-web.mjs");
    const module = await load();
    let gl;
    const ink = (x, y, width, height, canvas) => {
      const pixels = new Uint8Array(width * height * 4);
      raw.readPixels.call(
        gl,
        x,
        canvas - y - height,
        width,
        height,
        gl.RGBA,
        gl.UNSIGNED_BYTE,
        pixels
      );
      let white = 0,
        green = 0,
        blue = 0,
        black = 0,
        yellow = 0;
      for (let i = 0; i < pixels.length; i += 4) {
        white += pixels[i] > 200 && pixels[i + 1] > 200 && pixels[i + 2] > 200;
        green += pixels[i] < 60 && pixels[i + 1] > 200 && pixels[i + 2] < 60;
        blue += pixels[i] < 60 && pixels[i + 1] < 60 && pixels[i + 2] > 200;
        black += pixels[i] < 60 && pixels[i + 1] < 60 && pixels[i + 2] < 60;
        yellow += pixels[i] > 200 && pixels[i + 1] > 140 && pixels[i + 2] < 120;
      }
      return { white, green, blue, black, yellow };
    };
    const read = (x, y, height) => {
      const pixel = new Uint8Array(4);
      raw.readPixels.call(
        gl,
        x,
        height - 1 - y,
        1,
        1,
        gl.RGBA,
        gl.UNSIGNED_BYTE,
        pixel
      );
      return [...pixel.slice(0, 3)];
    };
    const error = () => module.UTF8ToString(module._test_error());
    const out = { opened: module._test_open() };
    gl = document.getElementById("canvas").getContext("webgl2");
    if (!out.opened) {
      out.error = error();
      return out;
    }
    out.coverage = [0, 1, 2, 3].map((cutout) => {
      const pixel = module._test_coverage(cutout) >>> 0;
      return [pixel >>> 24, (pixel >>> 16) & 255, (pixel >>> 8) & 255, pixel & 255];
    });
    out.first = module._test_present(128, 128, 1, 0, 1);
    out.error = error();
    out.pixels = {
      red: read(20, 20, 128),
      corner: read(4, 4, 128),
      glyph: read(52, 7, 128),
      image: read(72, 7, 128),
      three: read(105, 10, 128),
      half: read(6, 65, 128),
      overlap: read(18, 65, 128),
      outside: read(90, 60, 128),
      inside: read(100, 70, 128),
      shadow: read(72, 112, 128),
      clippedCube: read(71, 42, 128),
      cube: read(72, 42, 128)
    };
    out.realDraws = module._test_real_draws();
    out.sampled = read(105, 4, 128);
    out.alignedWidth = module._test_three_width();
    out.text = ink(4, 100, 44, 28, 128);
    out.editor = ink(38, 62, 48, 18, 128);
    out.emoji = ink(86, 104, 22, 22, 128);
    out.rasters = module.zxTextRasters;
    out.pending = read(118, 30, 128);
    out.svg = read(118, 46, 128);
    out.raw = read(118, 106, 128);
    for (let wait = 0; wait < 200 && !module._test_ready(); wait++) {
      await new Promise((resolve) => setTimeout(resolve, 10));
    }
    out.ready = module._test_ready();
    out.decoded = module._test_present(128, 128, 1, 0, 1);
    out.png = read(118, 30, 128);
    out.preserved = gl.getContextAttributes().preserveDrawingBuffer;
    const calls = counts.calls;
    out.idle = module._test_present(128, 128, 0, 0, 1);
    out.idleCalls = counts.calls - calls;
    const textures = counts.texImage2D;
    const before = counts.calls;
    out.recapture = module._test_present(128, 128, 1, 0, 1);
    out.recaptureCalls = counts.calls - before;
    out.recaptureTextures = counts.texImage2D - textures;
    out.recaptureRed = read(20, 20, 128);
    out.recaptureRasters = module.zxTextRasters;
    out.dense = module._test_present(256, 256, 1, 0, 2);
    out.denseRed = read(40, 40, 256);
    out.denseHalf = read(12, 130, 256);
    out.denseText = ink(8, 200, 88, 56, 256);
    out.denseRasters = module.zxTextRasters;
    // At 125% the glyph origin and the SVG's inset edge land on half pixels.
    // Compare the glyph coverage with Canvas2D before texture filtering.
    module._test_present(160, 160, 1, 0, 1.25);
    out.rounded = read(130, 5, 160);
    out.fractionalWidth = module._test_three_width();
    out.iconEdge = [read(142, 57, 160)[1], read(143, 57, 160)[1]];
    const ref = new OffscreenCanvas(48, 32).getContext("2d", {
      willReadFrequently: true
    });
    ref.letterSpacing = "0px";
    ref.fillStyle = "#fff";
    ref.font = "700 20px sans-serif";
    const baseline = Math.round(ref.measureText("Ziran").fontBoundingBoxAscent * 1.25);
    ref.setTransform(1.25, 0, 0, 1.25, 0, baseline);
    ref.fillText("Ziran", 0, 0);
    const alpha = ref.getImageData(0, 0, 48, baseline).data;
    const rendered = new Uint8Array(alpha.length);
    raw.readPixels.call(
      gl,
      8,
      160 - 125 - baseline,
      48,
      baseline,
      gl.RGBA,
      gl.UNSIGNED_BYTE,
      rendered
    );
    out.coverageError = 0;
    for (let y = 0; y < baseline; y++) {
      for (let x = 0; x < 48; x++) {
        const expected = alpha[(y * 48 + x) * 4 + 3];
        const actual = rendered[((baseline - 1 - y) * 48 + x) * 4];
        out.coverageError = Math.max(out.coverageError, Math.abs(expected - actual));
      }
    }
    const until = async (done) => {
      for (let wait = 0; wait < 500 && !done(); wait++) {
        await new Promise((resolve) => setTimeout(resolve, 10));
      }
    };
    module._test_width(0);
    module._test_width(1);
    await until(() => module._test_width(0) >= 0 && module._test_width(1) >= 0);
    out.widths = [module._test_width(0), module._test_width(1)];
    out.afterSizes = module._test_ready();
    // The browser takes the graphics context away and gives a new one.
    const context = gl.getExtension("WEBGL_lose_context");
    context.loseContext();
    out.whileLost = module._test_present(128, 128, 1, 0, 1);
    await new Promise((resolve) => setTimeout(resolve, 50));
    out.stillLost = module._test_present(128, 128, 1, 0, 1);
    out.lostError = module.UTF8ToString(module._test_error());
    context.restoreContext();
    await until(() => module._test_restored());
    out.restored = module._test_restored();
    const decoded = module._test_ready();
    module._test_present(128, 128, 1, 0, 1);
    await until(() => module._test_ready() > decoded);
    out.again = module._test_present(128, 128, 1, 0, 1);
    out.againError = module.UTF8ToString(module._test_error());
    out.back = {
      red: read(20, 20, 128),
      glyph: read(53, 9, 128),
      image: read(72, 7, 128),
      three: read(105, 10, 128),
      clippedCube: read(71, 42, 128),
      cube: read(72, 42, 128),
      png: read(118, 30, 128),
      svg: read(118, 46, 128),
      raw: read(118, 106, 128)
    };
    out.backText = ink(4, 100, 44, 28, 128);
    out.threeWidth = module._test_three_width();
    out.threeDraws = module._test_three_draws();
    out.viewportQueries = viewportQueries;
    module._test_close();
    return out;
  };
}

try {
  execFileSync(
    emcc,
    [
      "-std=gnu11",
      "-O2",
      "-Wall",
      "-Wextra",
      "-Werror",
      "-Isrc",
      "-DGPU_CHECK_ERRORS",
      "tests/gpu_web_test.c",
      "src/platform/web/gpu.c",
      "src/platform/web/gpu_capture.c",
      "src/platform/web/gpu_images.c",
      "src/ui/text_input.c",
      "src/ui/text_layout.c",
      "src/ui/text_field.c",
      "src/ui/bidi.c",
      "src/platform/gpu/scene.c",
      "src/ui/glide.c",
      "src/platform/gpu/pictures.c",
      "src/platform/gpu/renderer.c",
      "src/platform/gpu/three_snapshot.c",
      "modules/three/renderer.c",
      "modules/three/surface.c",
      "src/ui/scene3d.c",
      "src/ui/scene3d_layout.c",
      "src/ui/scene3d_geometry.c",
      "src/ui/scene3d_math.c",
      "src/ui/scene3d_color.c",
      "src/ui/masks.c",
      "src/ui/css/border.c",
      "src/ui/css/gradient.c",
      "src/ui/css/background.c",
      "--js-library",
      "src/platform/web/gpu-library.js",
      "--no-entry",
      "-sMIN_WEBGL_VERSION=2",
      "-sMAX_WEBGL_VERSION=2",
      "-sMODULARIZE=1",
      "-sEXPORT_ES6=1",
      "-sENVIRONMENT=web",
      "-sALLOW_MEMORY_GROWTH=1",
      "-sEXPORTED_RUNTIME_METHODS=UTF8ToString",
      "-o",
      path.join(output, "gpu-web.mjs")
    ],
    { cwd: root, stdio: "inherit", env: { ...process.env, EMCC_CORES: "2" } }
  );
  fs.writeFileSync(
    path.join(output, "index.html"),
    '<!doctype html><canvas id="canvas" style="width:128px;height:128px"></canvas>'
  );
  const browser = await chromium.launch({
    headless: true,
    executablePath:
      process.env.CHROMIUM ??
      execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    args: ["--use-gl=angle", "--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
  });
  try {
    const tab = await browser.newPage();
    const failures = [];
    tab.on("pageerror", (error) => failures.push(error.message));
    tab.on("console", (message) => {
      if (message.type() !== "log") {
        console.error(message.text());
      }
    });
    const types = {
      ".html": "text/html",
      ".mjs": "text/javascript",
      ".wasm": "application/wasm"
    };
    await tab.route("http://127.0.0.1/**", (route) => {
      const name = path.basename(new URL(route.request().url()).pathname);
      const file = path.join(output, name);
      if (!fs.existsSync(file)) {
        return route.abort();
      }
      return route.fulfill({ path: file, contentType: types[path.extname(name)] });
    });
    await tab.goto("http://127.0.0.1/index.html");
    const result = await tab.evaluate(page());
    assert.deepEqual(failures, []);
    assert.equal(result.opened, 1, result.error);
    assert.equal(result.first, 1, result.error);
    const near = (actual, expected, label) =>
      assert.ok(
        actual.every((value, index) => Math.abs(value - expected[index]) <= 3),
        `${label}: ${actual} expected ${expected}`
      );
    near(result.coverage[0].slice(0, 3), [255, 0, 0], "multisampled opaque plane");
    near(result.coverage[1], [128, 0, 128, 255], "half of the samples covered");
    near(result.coverage[2], [255, 0, 0, 255], "cutout above the alpha test");
    near(result.coverage[3], [0, 0, 255, 255], "cutout below the alpha test");
    near(result.pixels.red, [255, 0, 0], "rounded rect");
    near(result.pixels.corner, [0, 0, 0], "rounded corner");
    near(result.pixels.glyph, [255, 255, 255], "glyph atlas");
    near(result.pixels.image, [0, 0, 255], "shared image");
    assert.equal(
      result.alignedWidth,
      24,
      "resolve all four samples during composition"
    );
    assert.equal(
      result.fractionalWidth,
      30,
      "resolve two rows for a fractional height"
    );
    near(result.sampled, [128, 128, 0], "average four samples");
    near(result.rounded, [126, 129, 0], "interpolate resolved rows");
    near(result.pixels.three, [0, 255, 0], "Three framebuffer");
    assert.equal(result.viewportQueries, 0, "Three already knows its viewport");
    near(result.pixels.half, [128, 0, 0], "opacity group");
    near(result.pixels.overlap, [128, 0, 0], "opacity group overlap");
    near(result.pixels.outside, [0, 0, 0], "elliptical clip outside");
    near(result.pixels.inside, [255, 0, 0], "elliptical clip inside");
    const [red, green, blue] = result.pixels.cube;
    assert.ok(
      red > 200 && green < 60 && blue < 60,
      `Three renderer in the presenter context: ${result.pixels.cube}`
    );
    near(result.pixels.clippedCube, [0, 0, 0], "Three left half clipped");
    assert.equal(result.realDraws, 1);
    assert.ok(result.pixels.shadow[2] > 0, `box shadow: ${result.pixels.shadow}`);
    assert.ok(result.text.white > 20, `text ink: ${JSON.stringify(result.text)}`);
    assert.ok(result.text.green > 10, `text underline: ${JSON.stringify(result.text)}`);
    assert.ok(
      result.editor.white > 100 && result.editor.blue > 20 && result.editor.black > 10,
      `editor field, selection and caret: ${JSON.stringify(result.editor)}`
    );
    assert.ok(result.emoji.yellow > 80, `emoji: ${JSON.stringify(result.emoji)}`);
    assert.equal(result.emoji.blue, 0, "emoji keep their colors in blue text");
    assert.equal(result.rasters, 4);
    near(result.pending, [0, 0, 0], "pending PNG decode draws nothing");
    near(result.svg, [0, 255, 0], "SVG path raster");
    near(result.raw, [0, 0, 255], "raw RGBA frame");
    assert.equal(result.ready, 1, "browser PNG decode completes once");
    assert.equal(result.decoded, 1);
    near(result.png, [255, 0, 0], "decoded PNG");
    assert.equal(result.idle, 0);
    assert.equal(result.idleCalls, 0, "idle presentation must not call WebGL");
    assert.equal(result.recapture, 0, "an unchanged recapture must not submit");
    assert.equal(
      result.recaptureCalls,
      0,
      "an unchanged recapture must not call WebGL"
    );
    assert.equal(result.recaptureTextures, 0, "unchanged resources must not upload");
    assert.equal(result.preserved, true);
    near(result.recaptureRed, [255, 0, 0], "recaptured rect");
    assert.equal(result.recaptureRasters, 4, "unchanged text must not rasterize again");
    assert.equal(result.dense, 1, result.error);
    near(result.denseRed, [255, 0, 0], "device density");
    near(result.denseHalf, [128, 0, 0], "device density opacity");
    assert.equal(result.denseRasters, 8);
    assert.ok(result.denseText.white > 4 * result.text.white * 0.6, "dense text ink");
    assert.ok(
      result.coverageError <= 3,
      `glyph coverage error ${result.coverageError}, SVG ${result.iconEdge}`
    );
    near(result.iconEdge, [0, 255], "fractional-density SVG edge");
    assert.deepEqual(result.widths, [2, 0], "natural size, and none of damaged data");
    assert.equal(
      result.afterSizes,
      result.ready,
      "size callbacks are separate from pixel uploads"
    );
    assert.equal(result.whileLost, 0, "a lost context is no error");
    assert.equal(result.stillLost, 0);
    assert.equal(result.lostError, "");
    assert.equal(result.restored, 1);
    assert.ok(result.again >= 0, result.againError);
    near(result.back.red, [255, 0, 0], "rect after a lost context");
    near(result.back.glyph, [255, 255, 255], "glyph after a lost context");
    near(result.back.image, [0, 0, 255], "kept image after a lost context");
    near(result.back.three, [0, 255, 0], "Three after a lost context");
    near(result.back.clippedCube, [0, 0, 0], "Three clip after context restore");
    assert.ok(result.back.cube[0] > 200, `cube: ${result.back.cube}`);
    near(result.back.png, [255, 0, 0], "PNG after a lost context");
    near(result.back.svg, [0, 255, 0], "SVG after a lost context");
    near(result.back.raw, [0, 0, 255], "raw frame after a lost context");
    assert.ok(result.backText.white > 20, "text after a lost context");
    console.log(
      "gpu_web_test: shared C renderer drew in WebGL 2 with zero idle calls and no unchanged uploads, also after a lost context"
    );
  } finally {
    await browser.close();
  }
} finally {
  fs.rmSync(output, { recursive: true, force: true });
}
