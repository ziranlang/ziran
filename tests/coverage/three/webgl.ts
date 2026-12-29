// Both scenes draw into real WebGL2 canvases in an offline browser.
import { createHash } from "node:crypto";
import { pathToFileURL } from "node:url";
import { readerSetup } from "../../../src/zx/reader.ts";
import { deepStrictEqual, strictEqual } from "node:assert";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { buildSync } from "esbuild";
import { withBrowser } from "./oracle.ts";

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
  // Match the linear output color space of the subsequent cube UV pass.
  renderer.setRenderTarget(external);
  const generator = new THREE.PMREMGenerator(renderer);
  const projections: boolean[] = [];
  const used = new Set<WebGLProgram>();
  const draw = gl.drawArrays.bind(gl);
  gl.drawArrays = (mode, first, count) => {
    used.add(gl.getParameter(gl.CURRENT_PROGRAM));
    draw(mode, first, count);
  };
  function precompile(compile: () => void, type: number) {
    const n = linked.length;
    compile();
    compile();
    const program = linked[n];
    if (linked.length !== n + 1 || !gl.getProgramParameter(program, gl.LINK_STATUS)) {
      throw new Error("Projection shader link failure " + type);
    }
    let sampler = false;
    for (let i = 0; i < gl.getProgramParameter(program, gl.ACTIVE_UNIFORMS); i++) {
      const info = gl.getActiveUniform(program, i)!;
      if (info.name === "envMap" && info.type === type) {
        sampler = true;
      }
    }
    projections.push(sampler);
    return program;
  }
  const cubeProgram = precompile(
    () => generator.compileCubemapShader(),
    gl.SAMPLER_CUBE
  );
  const panoProgram = precompile(
    () => generator.compileEquirectangularShader(),
    gl.SAMPLER_2D
  );
  renderer.setRenderTarget(null);
  function image(width: number, height: number, low: number, high: number) {
    const data = new Uint8Array(width * height * 4);
    for (let i = 0; i < data.length; i += 4) {
      const bits = i < data.length / 2 ? low : high;
      data.set([bits & 1 ? 255 : 0, bits & 2 ? 255 : 0, bits & 4 ? 255 : 0, 255], i);
    }
    const texture = new THREE.DataTexture(
      data,
      width,
      height,
      THREE.RGBAFormat,
      THREE.UnsignedByteType
    );
    texture.needsUpdate = true;
    return texture;
  }
  function centers(map: any) {
    const sample = new Uint16Array(4),
      values: number[] = [];
    for (let i = 0; i < 6; i++) {
      renderer.readRenderTargetPixels(
        map,
        8 + 16 * (i % 3),
        i < 3 ? 8 : 24,
        1,
        1,
        sample
      );
      values.push(...sample);
    }
    map.dispose();
    return values;
  }
  const cube = new THREE.CubeTexture(
    [1, 2, 3, 4, 5, 6].map((bits) => image(16, 16, bits, bits))
  );
  cube.needsUpdate = true;
  const faces = centers(generator.fromCubemap(cube));
  projections.push(used.has(cubeProgram), !used.has(panoProgram));
  const panorama = image(64, 32, 1, 4);
  panorama.mapping = THREE.EquirectangularReflectionMapping;
  const hemispheres = centers(generator.fromEquirectangular(panorama));
  projections.push(used.has(panoProgram), gl.getError() === gl.NO_ERROR);
  generator.dispose();
  renderer.dispose();
  return {
    loss,
    recovered,
    before,
    after,
    changed,
    faces,
    hemispheres,
    projections,
    compiled,
    asyncFrame,
    bindings,
    framebuffer,
    textures,
    preserved: Array.from(preserved)
  };
}

const hash = (data: string | Buffer) => createHash("sha256").update(data).digest("hex");

export async function webgl(image: string) {
  const bytes = fs.readFileSync(image);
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
  return withBrowser(async (browser) => {
    const page = await browser.newPage({ offline: true });
    await page.route("**/*", (route) => {
      const url = route.request().url();
      if (url === "https://three.invalid/") {
        return route.fulfill({ contentType: "text/html", body: "<!doctype html>" });
      }
      if (url === "https://three.invalid/three.zx") {
        return route.fulfill({ body: bytes, contentType: "application/octet-stream" });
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
    deepStrictEqual(actual.projections, expected.projections);
    deepStrictEqual(actual.projections, Array(6).fill(true));
    const half = 0x3c00;
    deepStrictEqual(
      actual.faces,
      [2, 3, 5, 1, 4, 6].flatMap((bits) => [
        bits & 1 ? half : 0,
        bits & 2 ? half : 0,
        bits & 4 ? half : 0,
        half
      ])
    );
    deepStrictEqual(actual.hemispheres.slice(4, 8), [0, 0, half, half]);
    deepStrictEqual(actual.hemispheres.slice(16, 20), [half, 0, 0, half]);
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
    // Emit observations only after the entire comparison succeeds. A missing
    // context, timeout or mismatched pixel cannot earn a WebGL2 pass.
    const evidence = {
      "WebGLRenderer.instance.forceContextLoss": [actual.loss],
      "WebGLRenderer.instance.forceContextRestore": [
        actual.recovered,
        actual.after.slice(544, 548),
        actual.changed.slice(544, 548)
      ],
      "WebGLRenderer.instance.setRenderTargetFramebuffer": [
        actual.bindings[0],
        actual.framebuffer.slice(544, 548),
        actual.preserved
      ],
      "WebGLRenderer.instance.setRenderTargetTextures": [
        actual.bindings.slice(1),
        actual.textures.slice(544, 548)
      ],
      "WebGLRenderer.instance.compile": [
        actual.compiled.slice(0, 6),
        actual.before.slice(544, 548)
      ],
      "WebGLRenderer.instance.compileAsync": [
        actual.compiled.slice(6),
        actual.asyncFrame.slice(544, 548)
      ],
      "PMREMGenerator.prototype.compileCubemapShader": [
        actual.projections[0],
        actual.projections[2],
        actual.faces
      ],
      "PMREMGenerator.prototype.compileEquirectangularShader": [
        actual.projections[1],
        actual.projections[4],
        actual.hemispheres
      ]
    };
    const cases = Object.entries(evidence).map(([feature, values]) => ({
      id: `three.${feature}.webgl2`,
      feature,
      status: "pass" as const,
      backends: { webgl2: "pass" as const },
      detail: `WebGL2 only, Three.js r180 reference matched ${JSON.stringify(values)}`
    }));
    return {
      cases,
      measurement: {
        module_sha256: hash(bytes),
        bundle_sha256: hash(bundle),
        observations_sha256: hash(JSON.stringify(actual)),
        browser: browser.version(),
        rgba_bytes: 6 * actual.before.length,
        half_float_components: actual.faces.length + actual.hemispheres.length
      }
    };
  });
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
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
    const result = await webgl(image);
    console.log(result.cases.length, "WebGL2 members passed", result.measurement);
  } finally {
    fs.rmSync(scratch, { recursive: true, force: true });
  }
}
