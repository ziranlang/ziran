import fs from "node:fs";
import path from "node:path";
import { spawn } from "node:child_process";
import { setTimeout as delay } from "node:timers/promises";

// Both hosts play into the same private sink. Its monitor is the only capture
// source. No desktop audio service, speakers, or microphone participate.
export async function audioHost(directory: string, env: NodeJS.ProcessEnv) {
  const runtime = path.join(directory, "sound");
  fs.mkdirSync(runtime, { mode: 0o700 });
  const socket = path.join(runtime, "native");
  Object.assign(env, {
    PULSE_RUNTIME_PATH: runtime,
    PULSE_STATE_PATH: runtime,
    PULSE_CONFIG_PATH: runtime,
    PULSE_SERVER: `unix:${socket}`,
    PULSE_SOURCE: "loveinput",
    PULSE_SINK: "love",
    PULSE_COOKIE: path.join(runtime, "cookie")
  });
  const server = spawn(
    "pulseaudio",
    [
      "-n",
      "--daemonize=no",
      "--use-pid-file=no",
      "--exit-idle-time=-1",
      "--log-level=error",
      ...(env.PULSE_DLPATH ? [`--dl-search-path=${env.PULSE_DLPATH}`] : []),
      "-L",
      "module-null-sink sink_name=love",
      "-L",
      "module-remap-source master=love.monitor source_name=loveinput",
      "-L",
      "module-native-protocol-unix"
    ],
    { env: { ...env, XDG_RUNTIME_DIR: runtime }, stdio: ["ignore", "ignore", "pipe"] }
  );
  let message = "";
  server.stderr.on("data", (chunk) => {
    message = (message + chunk).slice(-1200);
  });
  server.on("error", (error) => {
    message = error.message;
  });
  const closed = new Promise<void>((resolve) => server.once("close", () => resolve()));
  async function stop() {
    if (server.pid && server.exitCode === null && server.signalCode === null) {
      server.kill();
    }
    await closed;
  }
  for (let i = 0; i < 200 && server.pid && server.exitCode === null; i++) {
    if (fs.existsSync(socket)) {
      return stop;
    }
    await delay(20);
  }
  await stop();
  throw Error(`Could not start isolated PulseAudio monitor. ${message}`);
}
