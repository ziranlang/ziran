// Run under a private Xvfb display. Both scenes draw into real WebGL2 canvases.
import { readerSetup } from "../../../src/zx/reader.ts";
import { deepStrictEqual, strictEqual } from "node:assert";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { buildSync } from "esbuild";
import { chromium } from "playwright-core";

async function exercise(THREE: any) {
  const canvas = document.createElement("canvas");
  canvas.width = canvas.height = 16;
  const gl = canvas.getContext("webgl2", {
    antialias: false,
    preserveDrawingBuffer: true
  })!;
  if (!gl || !gl.getExtension("WEBGL_lose_context")) {
    throw new Error("WebGL2 context loss extension unavailable");
  }
  const linked: WebGLProgram[] = [];
  const link = gl.linkProgram.bind(gl);
  gl.linkProgram = (program) => {
    link(program);
    linked.push(program);
  };
  const renderer = new THREE.WebGLRenderer({ canvas, context: gl });
  if (renderer.getContext() !== gl) {
    throw new Error("renderer context mismatch");
  }
  const scene = new THREE.Scene(),
    camera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0.1, 4);
  camera.position.z = 2;
  const material = new THREE.MeshBasicMaterial({ color: 0xff0000 });
  const mesh = new THREE.Mesh(new THREE.PlaneGeometry(1, 1), material);
  scene.add(mesh);
  scene.background = new THREE.Color(0x0000ff);
  function frame() {
    renderer.render(scene, camera);
    const pixels = new Uint8Array(16 * 16 * 4);
    gl.readPixels(0, 0, 16, 16, gl.RGBA, gl.UNSIGNED_BYTE, pixels);
    if (gl.getError() !== gl.NO_ERROR) {
      throw new Error("WebGL readback failed");
    }
    return Array.from(pixels);
  }
  function event(type: string) {
    return new Promise<boolean>((resolve, reject) => {
      const timeout = setTimeout(() => reject(new Error(type + " timed out")), 5000);
      canvas.addEventListener(
        type,
        (e) => {
          clearTimeout(timeout);
          setTimeout(() => resolve(e.defaultPrevented), 0);
        },
        { once: true }
      );
    });
  }
  const start = linked.length;
  const prepared = renderer.compile(scene, camera);
  const sync = linked[start];
  const compiled = [
    prepared.size === 1,
    prepared.has(material),
    linked.length === start + 1,
    gl.getProgramParameter(sync, gl.LINK_STATUS)
  ];
  const before = frame();
  compiled.push(
    gl.getParameter(gl.CURRENT_PROGRAM) === sync,
    linked.length === start + 1
  );
  const prior = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, prior);
  const valid = gl.isBuffer(prior);
  const lost = event("webglcontextlost");
  renderer.forceContextLoss();
  const handled = await lost;
  const loss = [
    valid,
    handled,
    gl.isContextLost(),
    gl.getError() === gl.CONTEXT_LOST_WEBGL
  ];
  renderer.render(scene, camera);
  const restored = event("webglcontextrestored");
  renderer.forceContextRestore();
  await restored;
  const recovered = [gl.isContextLost(), gl.isBuffer(prior)];
  const after = frame();
  material.color.setHex(0x00ff00);
  const changed = frame();
  const raw = new THREE.RawShaderMaterial({
    vertexShader:
      "precision highp float; attribute vec3 position; void main(){gl_Position=vec4(position,1.0);}",
    fragmentShader:
      "precision highp float; void main(){gl_FragColor=vec4(0.,1.,1.,1.);}"
  });
  mesh.material = raw;
  const count = linked.length;
  const promise = renderer.compileAsync(scene, camera);
  compiled.push(
    typeof promise.then === "function",
    (await promise) === scene,
    linked.length === count + 1,
    gl.getProgramParameter(linked[count], gl.LINK_STATUS)
  );
  const asyncFrame = frame();
  compiled.push(
    gl.getParameter(gl.CURRENT_PROGRAM) === linked[count],
    linked.length === count + 1
  );
  mesh.material = material;
  function texture(format: number) {
    const handle = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, handle);
    gl.texStorage2D(gl.TEXTURE_2D, 1, format, 16, 16);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.bindTexture(gl.TEXTURE_2D, null);
    return handle;
  }
  const fbo = gl.createFramebuffer(),
    first = texture(gl.RGBA8);
  gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
  gl.framebufferTexture2D(
    gl.FRAMEBUFFER,
    gl.COLOR_ATTACHMENT0,
    gl.TEXTURE_2D,
    first,
    0
  );
  gl.bindFramebuffer(gl.FRAMEBUFFER, null);
  const external = new THREE.WebGLRenderTarget(16, 16, { depthBuffer: false });
  renderer.setRenderTargetFramebuffer(external, fbo);
  renderer.setRenderTarget(external);
  const bindings = [gl.getParameter(gl.FRAMEBUFFER_BINDING) === fbo];
  material.color.setHex(0xffff00);
  const framebuffer = frame();
  renderer.setRenderTarget(null);
  const color = texture(gl.RGBA8),
    depth = texture(gl.DEPTH_COMPONENT24);
  const target = new THREE.WebGLRenderTarget(16, 16);
  target.depthTexture = new THREE.DepthTexture(16, 16);
  renderer.setRenderTargetTextures(target, color, depth);
  renderer.setRenderTarget(target);
  function attachment(point: number) {
    return gl.getFramebufferAttachmentParameter(
      gl.FRAMEBUFFER,
      point,
      gl.FRAMEBUFFER_ATTACHMENT_OBJECT_NAME
    );
  }
  bindings.push(
    attachment(gl.COLOR_ATTACHMENT0) === color,
    attachment(gl.DEPTH_ATTACHMENT) === depth,
    gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE
  );
  material.color.setHex(0xff00ff);
  const textures = frame();
  renderer.setRenderTarget(external);
  const preserved = new Uint8Array(4);
  gl.readPixels(8, 8, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, preserved);
  renderer.setRenderTarget(null);
  bindings.push(gl.getParameter(gl.FRAMEBUFFER_BINDING) === null);
  renderer.dispose();
  return {
    loss,
    recovered,
    before,
    after,
    changed,
    compiled,
    asyncFrame,
    bindings,
    framebuffer,
    textures,
    preserved: Array.from(preserved)
  };
}

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "three-webgl-"));
try {
  const image = path.join(scratch, "three.zx");
  execFileSync("./ziran", [
    "build",
    "modules/three/three.ts",
    "--target",
    "zx",
    "-o",
    image
  ]);
  const bundle = buildSync({
    stdin: {
      contents: `${readerSetup()}import {Runtime} from './src/platform/web/runtime.ts';import {decode} from './src/zx/format.ts';import * as reference from 'three';
    globalThis.runGraphics=async()=>{
      const exercise=${exercise.toString()};
      const expected=await exercise(reference);
      const image=decode(new Uint8Array(await (await fetch('/three.zx')).arrayBuffer()));
      const runtime=new Runtime(image);await runtime.start();
      const root=image.modules[image.root];const name=image.strings[root.id];
      const api={};for(const item of root.exports){const key=image.strings[item.name];if(key!=='[[evaluate]]')api[key]=runtime.export(name,key);}
      return [expected,await exercise(api)];
    };`,
      resolveDir: process.cwd()
    },
    loader: { ".wasm": "binary" },
    bundle: true,
    write: false,
    platform: "browser",
    target: "es2022",
    format: "esm"
  }).outputFiles[0].text;
  const browser = await chromium.launch({
    executablePath:
      process.env.CHROMIUM ??
      execFileSync("which", ["chromium"], { encoding: "utf8" }).trim(),
    headless: false,
    args: ["--enable-unsafe-swiftshader", "--mute-audio"]
  });
  try {
    const page = await browser.newPage({ offline: true });
    await page.route("**/*", (route) => {
      const url = route.request().url();
      if (url === "https://three.invalid/") {
        return route.fulfill({ contentType: "text/html", body: "<!doctype html>" });
      }
      if (url === "https://three.invalid/three.zx") {
        return route.fulfill({ path: image });
      }
      return route.abort();
    });
    await page.goto("https://three.invalid/");
    await page.addScriptTag({ content: bundle, type: "module" });
    const [expected, actual] = await page.evaluate(() =>
      (globalThis as any).runGraphics()
    );
    deepStrictEqual(actual.loss, [true, true, true, true]);
    deepStrictEqual(actual.recovered, [false, false]);
    deepStrictEqual(actual.before, actual.after);
    deepStrictEqual(actual.compiled, Array(12).fill(true));
    deepStrictEqual(actual.asyncFrame.slice(544, 548), [0, 255, 255, 255]);
    deepStrictEqual(actual.bindings, [true, true, true, true, true]);
    deepStrictEqual(actual.preserved, [255, 255, 0, 255]);
    deepStrictEqual(actual.textures.slice(544, 548), [255, 0, 255, 255]);
    for (const field of [
      "before",
      "after",
      "changed",
      "asyncFrame",
      "framebuffer",
      "textures"
    ]) {
      strictEqual(actual[field].length, 1024);
      for (let i = 0; i < 1024; i++) {
        strictEqual(actual[field][i], expected[field][i], field + " component " + i);
      }
    }
    deepStrictEqual(actual.before.slice(544, 548), [255, 0, 0, 255]);
    deepStrictEqual(actual.changed.slice(544, 548), [0, 255, 0, 255]);
    deepStrictEqual(actual, expected);
    console.log(
      "WebGL2 loss and restoration, invalidated buffer and external framebuffer and textures, shader preparation, 6144 exact RGBA components passed"
    );
  } finally {
    await browser.close();
  }
} finally {
  fs.rmSync(scratch, { recursive: true, force: true });
}
