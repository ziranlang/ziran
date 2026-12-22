// Supplemental SDL comparison. The pinned Linux release uses GLFW, which
// cannot drive vibration. Keep this result out of the cross-platform score.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freezeNativeRuntime, nativeLinker } from "../native.ts";

const env: NodeJS.ProcessEnv = {
  ...process.env,
  HARMONY_DESKTOP_RECOVERY: "0",
  SDL_VIDEODRIVER: "x11"
};
for (const key of [
  "DISPLAY",
  "WAYLAND_DISPLAY",
  "XAUTHORITY",
  "DBUS_SESSION_BUS_ADDRESS"
]) {
  delete env[key];
}

function run(command: string, args: string[]) {
  return execFileSync(command, args, {
    env,
    encoding: "utf8",
    stdio: ["ignore", "pipe", "inherit"]
  });
}

const dir = fs.mkdtempSync(path.join(os.tmpdir(), "raylib-vibration-"));
try {
  const upstream =
    process.env.RAYLIB_SDL_SOURCE ?? path.join(dir, "rcore_desktop_sdl.c");
  if (!process.env.RAYLIB_SDL_SOURCE) {
    run("curl", [
      "-fsSL",
      "https://raw.githubusercontent.com/raysan5/raylib/6.2/src/platforms/rcore_desktop_sdl.c",
      "-o",
      upstream
    ]);
  }
  const source = fs.readFileSync(upstream, "utf8");
  assert.equal(
    createHash("sha256").update(source).digest("hex"),
    "7c1bc0b35890c5a5f4b6139f624c3322109d6c832fed305386bcbe506995d7de"
  );
  const implementation = source.match(/^void SetGamepadVibration\([^]*?^}/m);
  assert.ok(implementation);
  fs.writeFileSync(path.join(dir, "vibration-reference.h"), implementation[0] + "\n");
  const cc = process.env.CC ?? "cc";
  const fixture = path.join(import.meta.dirname, "vibration-sdl.c");
  const service = JSON.parse(
    fs.readFileSync("modules/host/service.json", "utf8")
  ).native;
  function flags(kind: string) {
    return run("sh", ["tools/native-env", "pkg-config", kind, ...service.packages])
      .trim()
      .split(/\s+/)
      .filter(Boolean);
  }
  const includes = ["-Imodules/host", ...flags("--cflags")];
  const libs = flags("--libs");
  const reference = path.join(dir, "reference");
  run(cc, [
    "-std=c99",
    "-O2",
    "-DRAYLIB_REFERENCE",
    `-I${dir}`,
    ...includes,
    fixture,
    ...libs,
    "-o",
    reference
  ]);
  const expected = run("tools/private-display", [reference]);
  assert.equal(
    expected.split("\n").filter((line) => line.startsWith("motors ")).length,
    6
  );
  assert.ok(
    expected.includes("during capped effect\nmotors 0 0\nafter capped effect\n")
  );
  const image = path.join(dir, "vibration.zx");
  run("./ziran", [
    "build",
    path.join(import.meta.dirname, "vibration.c"),
    "--target",
    "zx",
    "-o",
    image
  ]);
  run("make", ["-s", "-j1", "build/ziran-run"]);
  const sources = [
    fixture,
    ...service.sources.map((file: string) => path.join("modules/host", file))
  ];
  const provider = path.join(dir, "vibration.so");
  run(cc, [
    "-std=gnu11",
    "-O2",
    "-shared",
    "-fPIC",
    "-Isrc",
    ...includes,
    "src/zx/provider_abi.c",
    ...sources,
    ...libs,
    "-lm",
    "-o",
    provider
  ]);
  const config = path.join(dir, "vibration.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      image,
      libraries: [{ path: provider, name: "host", entry: "vibration_prepare" }]
    })
  );
  assert.equal(
    run("tools/private-display", ["build/ziran-run", "--config", config]),
    expected
  );
  const runtime = freezeNativeRuntime(
    process.cwd(),
    dir,
    run,
    "src",
    [...sources, "modules/host/services.c"],
    includes
  )();
  const native = nativeLinker(
    dir,
    run,
    "build/ziran-compile",
    "src",
    runtime,
    "vibration_prepare",
    libs
  )(image);
  assert.equal(run("tools/private-display", [native]), expected);
  console.log(
    "ZX and native matched the raylib SDL motor and stop events.\n" + expected
  );
} finally {
  fs.rmSync(dir, { recursive: true, force: true });
}
