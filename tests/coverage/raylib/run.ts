import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { freeze, freezeWorker } from "../freeze.ts";
import { agrees, observations as parse } from "../graphics.ts";

function observations(output: string) {
  return parse(output, true);
}

export function raylib(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  suite: "raylib" | "raygui" = "raylib"
) {
  env = { ...env, HARMONY_DESKTOP_RECOVERY: "0", SDL_VIDEODRIVER: "x11" };
  for (const key of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[key];
  }
  const dir = path.join(scratch, suite);
  fs.mkdirSync(dir, { recursive: true });
  function run(command: string, args: string[], cwd = root) {
    return execFileSync(command, args, {
      cwd,
      env,
      encoding: "utf8",
      // The optimized native translation unit includes the entire API suite.
      timeout: args.some((arg) => arg.endsWith("/program.c")) ? 1800000 : 600000
    });
  }
  const frozen = freeze(suite, root, dir, run, { audio: suite === "raylib" });
  const { compiler, runner, worker, native, capture, finish } = frozen;
  const source = `tests/coverage/${suite}/cases.c`;
  const image = path.join(dir, "cases.zx");
  const reference = run("python3", [
    "tests/coverage/raylib/reference.py",
    path.join(dir, "upstream"),
    "--suite",
    suite
  ]);
  const expected = observations(reference);
  run(compiler, ["source", source, "-o", image]);
  // The C frontend reads the module headers while compiling this program.
  for (const item of capture.inputs) {
    if (
      /^(modules\/(ray(lib|gui)|zip|raster|audio|files|bytes|crypto)\/|tests\/coverage\/ray(lib|gui)\/|src\/compiler\/c99\/include\/)/.test(
        item.path
      )
    ) {
      const hash = createHash("sha256")
        .update(fs.readFileSync(path.join(root, item.path)))
        .digest("hex");
      if (hash !== item.sha256) {
        throw Error(`Input changed while compiling: ${item.path}`);
      }
    }
  }
  function compare(
    file: string,
    wanted: Map<string, string>,
    observed: Record<string, Map<string, string>>
  ) {
    for (const cases of Object.values(observed)) {
      if ([...cases.keys()].some((name) => !wanted.has(name))) {
        throw Error("Unexpected C API observation");
      }
    }
    const program = fs.readFileSync(path.join(root, file), "utf8");
    const members = program.includes('#include "members.h"')
      ? fs.readFileSync(path.join(root, path.dirname(file), "members.h"), "utf8")
      : "";
    const probes = new Set(
      Array.from(
        (program + "\n" + members).matchAll(
          /^\s*(?:HEADER|ICON_CASE|STATE_CASE|STYLE_CASE)\(\s*(\w+(?:\.\w+)?)\s*[,)]/gm
        ),
        ([, name]) => `header/${name}`
      )
    );
    for (const probe of probes) {
      if (!wanted.has(probe)) {
        throw Error(`No upstream observation for ${probe}`);
      }
    }
    return Array.from(wanted, ([feature, value]) => {
      if (feature.startsWith("header/")) {
        if (!probes.has(feature)) {
          throw Error(`No header probe for ${feature}`);
        }
      } else if (!new RegExp(`\\b${feature}\\s*\\(`).test(program)) {
        throw Error(`No call to ${feature}`);
      }
      const errors: string[] = [];
      const backends: Record<string, string> = { compile: "pass" };
      for (const [backend, cases] of Object.entries(observed)) {
        const observation = cases.get(feature);
        backends[backend] = agrees(value, observation) ? "pass" : "fail";
        if (backends[backend] === "fail") {
          errors.push(`${backend} expected ${value}, got ${observation}`);
        }
      }
      return {
        id: `${path.basename(file)}-${feature}`,
        feature,
        status: errors.length ? ("fail" as const) : ("pass" as const),
        backends,
        ...(errors.length ? { detail: errors.join("\n") } : {})
      };
    });
  }
  const results: ReturnType<typeof compare> = [];
  const references = [reference];
  const browserWorker = path.join(dir, "browser.mjs");
  freezeWorker(
    root,
    path.join(root, "tests/coverage/raylib/browser.ts"),
    browserWorker
  );
  const main = suite === "raygui" ? "controls" : "graphics";
  const mainWeb = path.join(dir, main);
  const mainFeatures = path.join(dir, `${main}-features.json`);
  fs.writeFileSync(mainFeatures, JSON.stringify([...expected.keys()]));
  run(compiler, ["build", image, "--target", "web", "-o", mainWeb]);
  frozen.verifyInputs();
  if (!fs.readFileSync(image).equals(fs.readFileSync(mainWeb + "-web.zx"))) {
    throw Error(`Packaged ${suite} image differs from the interpreter image`);
  }
  frozen.addArtifacts({
    [suite === "raygui" ? "browser_worker" : "audio_browser_worker"]: browserWorker,
    [`${main}_image`]: image,
    [`${main}_web_html`]: mainWeb + ".html",
    [`${main}_web_js`]: mainWeb + ".js",
    [`${main}_web_image`]: mainWeb + "-web.zx"
  });
  if (suite === "raygui") {
    process.stderr.write("Raygui browser and native execution artifacts frozen.\n");
  } else {
    const audioSource = "tests/coverage/raylib/audio.c";
    const audioImage = path.join(dir, "audio.zx");
    const audioReference = run("python3", [
      "tests/coverage/raylib/reference.py",
      path.join(dir, "upstream-audio"),
      "--audio"
    ]);
    const audioExpected = observations(audioReference);
    if ([...audioExpected.keys()].some((name) => expected.has(name))) {
      throw Error("Duplicate main/audio C API case");
    }
    run(compiler, ["source", audioSource, "-o", audioImage]);
    frozen.verifyInputs();
    const web = path.join(dir, "audio-web");
    run(compiler, ["build", audioImage, "--target", "web", "-o", web]);
    frozen.verifyInputs();
    frozen.addArtifacts({
      audio_image: audioImage,
      audio_web_html: web + ".html",
      audio_web_js: web + ".js",
      audio_web_image: web + "-web.zx",
      audio_web_module: web + "-native-module.mjs",
      audio_web_wasm: web + ".wasm"
    });
    if (!frozen.windowNative) {
      throw Error("Window service is missing");
    }
    const seen = new Set([...expected.keys(), ...audioExpected.keys()]);
    const windows = ["window", "managed", "borderless"].map((program) => {
      const source = `tests/coverage/raylib/${program}.c`;
      const image = path.join(dir, `${program}.zx`);
      const web = path.join(dir, `${program}-web`);
      const reference = run("python3", [
        "tests/coverage/raylib/reference.py",
        path.join(dir, `upstream-${program}`),
        `--${program}`
      ]);
      const expected = observations(reference);
      for (const name of expected.keys()) {
        if (seen.has(name)) {
          throw Error(`Duplicate window C API case: ${name}`);
        }
        seen.add(name);
      }
      run(compiler, ["source", source, "-o", image]);
      run(compiler, ["build", image, "--target", "web", "-o", web]);
      frozen.verifyInputs();
      frozen.addArtifacts({
        [`${program}_image`]: image,
        [`${program}_web_html`]: web + ".html",
        [`${program}_web_js`]: web + ".js",
        [`${program}_web_image`]: web + "-web.zx"
      });
      const config = path.join(dir, `${program}.json`);
      fs.writeFileSync(
        config,
        JSON.stringify({
          image,
          libraries: [
            { path: frozen.windowProvider, name: "host", entry: "zx_window_prepare" }
          ]
        })
      );
      const features = path.join(dir, `${program}-features.json`);
      fs.writeFileSync(features, JSON.stringify([...expected.keys()]));
      const driver = path.join(
        root,
        "tests/coverage/raylib",
        program === "window" ? "input.py" : "managed.py"
      );
      return { source, image, web, config, features, driver, reference, expected };
    });
    process.stderr.write("Raylib browser and native execution artifacts frozen.\n");
    const features = path.join(dir, "audio-features.json");
    fs.writeFileSync(features, JSON.stringify([...audioExpected.keys()]));
    const config = path.join(dir, "audio.json");
    fs.writeFileSync(
      config,
      JSON.stringify({
        image: audioImage,
        libraries: [
          { path: frozen.audioProvider, name: "audio", entry: "zx_audio_prepare" }
        ]
      })
    );
    const audioActual = {
      zx: observations(run(runner, ["--config", config], dir)),
      browser: observations(
        run(process.execPath, [browserWorker, root, web, features])
      ),
      native: observations(run(native(audioImage), [], dir))
    };
    results.push(...compare(audioSource, audioExpected, audioActual));
    references.push(audioReference);
    for (const test of windows) {
      const observed = {
        zx: observations(
          run("python3", [test.driver, runner, "--config", test.config], dir)
        ),
        browser: observations(
          run(process.execPath, [browserWorker, root, test.web, test.features])
        ),
        native: observations(
          run("python3", [test.driver, frozen.windowNative(test.image)], dir)
        )
      };
      results.push(...compare(test.source, test.expected, observed));
      references.push(test.reference);
    }
  }
  results.unshift(
    ...compare(source, expected, {
      zx: observations(run(runner, [image], dir)),
      portable: observations(run(process.execPath, [worker, image], dir)),
      browser: observations(
        run(process.execPath, [browserWorker, root, mainWeb, mainFeatures])
      ),
      native: observations(run(native(image), [], dir))
    })
  );
  return Object.assign(results, { measurement: finish(references) });
}
