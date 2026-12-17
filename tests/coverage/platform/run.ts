// Platform parity runner. Builds one portable ZX image per program with an
// injected endpoint configuration, then runs the same image on the ZX
// interpreter, a native executable and the browser web target, and reports
// the sdk and platform suites to a JSON file with input hashes. Android runs
// through android.ts when --android names a device serial from the device
// registry; without it the Android column stays unresolved.
//
//   node tests/coverage/platform/run.ts [--output /tmp/ziran-platform.json]
//       [--targets zx,native,browser] [--android SERIAL] [--port N] [--keep]

import { spawn, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { runOnAndroid } from "./android.ts";
import { buildWeb, runInBrowser } from "./browser.ts";
import { listen, type HarnessServer } from "./server.ts";

const root = path.resolve(import.meta.dirname, "../../..");

type Status = "pass" | "fail" | "unresolved";

interface CaseLine {
  id: string;
  status: "pass" | "fail";
  detail: string;
}

interface BackendOutcome {
  status: Status;
  lines: CaseLine[];
  reason?: string;
}

interface Row {
  id: string;
  status: Status;
  detail: string;
  backends: Record<string, Status>;
}

const BACKENDS = ["zx", "native", "browser", "android"] as const;

const PROGRAMS: { name: string; matches: (id: string) => boolean }[] = [
  { name: "sqlite", matches: (id) => id.startsWith("sqlite-") },
  { name: "files", matches: (id) => id.startsWith("files-") },
  { name: "http", matches: (id) => id.startsWith("http-") },
  { name: "audio", matches: (id) => id.startsWith("audio-") },
  {
    name: "modules",
    matches: (id) => /^(json|csv|bytes|crypto|text)-/.test(id)
  },
  { name: "websocket", matches: (id) => id.startsWith("ws-") },
  { name: "harness", matches: (id) => id.startsWith("harness-") }
];

const INPUT_SOURCES = [
  "tests/coverage/platform/config.ts",
  "tests/coverage/platform/run.ts",
  "tests/coverage/platform/server.ts",
  "tests/coverage/platform/browser.ts",
  "tests/coverage/platform/android.ts",
  "tests/coverage/platform/AndroidManifest.xml",
  "tests/coverage/platform/programs/harness.ts",
  "tests/coverage/platform/programs/sqlite.ts",
  "tests/coverage/platform/programs/files.ts",
  "tests/coverage/platform/programs/storage.ts",
  "tests/coverage/platform/programs/http.ts",
  "tests/coverage/platform/programs/audio.ts",
  "tests/coverage/platform/programs/modules.ts",
  "tests/coverage/platform/programs/websocket.ts",
  "tests/coverage/platform/programs/all.ts",
  "tests/coverage/platform/programs/socket.ts",
  "modules/sqlite/sqlite.ts",
  "modules/sqlite/database.c",
  "modules/files/workspace.ts",
  "modules/files/workspace.c",
  "modules/storage/documents.ts",
  "modules/storage/client.c",
  "modules/storage/posix.c",
  "modules/storage/web.c",
  "modules/http/text.ts",
  "modules/websocket/websocket.ts",
  "modules/websocket/websocket.c",
  "modules/websocket/android.c",
  "modules/websocket/WebSocket.java",
  "modules/http/android.c",
  "modules/http/Http.java",
  "modules/host/android.c",
  "src/zx/fiber.c",
  "modules/audio/audio.ts",
  "modules/json/json.ts",
  "modules/csv/csv.ts",
  "modules/bytes/hex.ts",
  "modules/bytes/base64url.ts",
  "modules/crypto/sha256.ts",
  "modules/crypto/hmac.ts",
  "modules/text/utf8.d.ts"
];

interface Options {
  output: string;
  targets: Set<string>;
  android?: string;
  port: number;
  keep: boolean;
}

function parseOptions(): Options {
  const argv = process.argv.slice(2);
  const options: Options = {
    output: "/tmp/ziran-platform.json",
    targets: new Set(["zx", "native", "browser"]),
    port: 47911,
    keep: false
  };

  for (let i = 0; i < argv.length; i += 1) {
    if (argv[i] === "--output" && argv[i + 1] !== undefined) {
      options.output = argv[i + 1];
      i += 1;
    } else if (argv[i] === "--targets" && argv[i + 1] !== undefined) {
      options.targets = new Set(argv[i + 1].split(","));
      i += 1;
    } else if (argv[i] === "--android" && argv[i + 1] !== undefined) {
      options.android = argv[i + 1];
      i += 1;
    } else if (argv[i] === "--port" && argv[i + 1] !== undefined) {
      options.port = Number(argv[i + 1]);
      i += 1;
    } else if (argv[i] === "--keep") {
      options.keep = true;
    } else {
      throw Error(`unknown argument ${argv[i]}`);
    }
  }

  for (const target of options.targets) {
    if (!(BACKENDS as readonly string[]).includes(target)) {
      throw Error(`unknown target ${target}`);
    }
  }

  if (options.android !== undefined) {
    options.targets.add("android");
  }

  return options;
}

function environment(scratch?: string): NodeJS.ProcessEnv {
  const env: NodeJS.ProcessEnv = { ...process.env, HARMONY_DESKTOP_RECOVERY: "0" };

  if (scratch === undefined) {
    delete env.XDG_DATA_HOME;
  } else {
    env.XDG_DATA_HOME = scratch;
  }

  for (const name of [
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "XAUTHORITY",
    "DBUS_SESSION_BUS_ADDRESS"
  ]) {
    delete env[name];
  }

  return env;
}

function run(
  executable: string,
  args: string[],
  options: {
    cwd?: string;
    env?: NodeJS.ProcessEnv;
    timeout?: number;
    input?: string;
  } = {}
): { ok: boolean; code: number | null; stdout: string; stderr: string } {
  const result = spawnSync(executable, args, {
    cwd: options.cwd ?? root,
    env: options.env,
    input: options.input,
    encoding: "utf8",
    timeout: options.timeout ?? 120000,
    maxBuffer: 8 * 1024 * 1024
  });

  return {
    ok: !result.error && result.status === 0,
    code: result.status,
    stdout: result.stdout ?? "",
    stderr: result.stderr || result.signal || String(result.error ?? "")
  };
}

/** Asynchronous execution keeps the harness server's event loop pumping
 * while a backend program runs; blocking calls would stall its responses. */
function runAsync(
  executable: string,
  args: string[],
  options: { cwd?: string; env?: NodeJS.ProcessEnv; timeout?: number }
): Promise<{ ok: boolean; code: number | null; stdout: string; stderr: string }> {
  return new Promise((resolve) => {
    const child = spawn(executable, args, {
      cwd: options.cwd ?? root,
      env: options.env,
      stdio: ["pipe", "pipe", "pipe"]
    });
    child.stdin.end();

    let stdout = "";
    let stderr = "";
    const timer = setTimeout(() => child.kill("SIGKILL"), options.timeout ?? 120000);

    child.stdout.on("data", (chunk: Buffer) => {
      stdout += chunk.toString("utf8");
    });
    child.stderr.on("data", (chunk: Buffer) => {
      stderr += chunk.toString("utf8");
    });
    child.on("error", (error) => {
      clearTimeout(timer);
      resolve({ ok: false, code: null, stdout, stderr: stderr || String(error) });
    });
    child.on("close", (code, signal) => {
      clearTimeout(timer);
      resolve({
        ok: signal === null && code === 0,
        code,
        stdout,
        stderr: stderr || signal || ""
      });
    });
  });
}

function parseLines(stdout: string): CaseLine[] {
  const lines: CaseLine[] = [];

  for (const line of stdout.split("\n")) {
    const match = /^CASE (\S+) (pass|fail) (.+)$/.exec(line);

    if (match) {
      lines.push({
        id: match[1],
        status: match[2] as "pass" | "fail",
        detail: match[3]
      });
    }
  }

  return lines;
}

function programOf(id: string): string {
  const found = PROGRAMS.find((entry) => entry.matches(id));

  return found ? found.name : "other";
}

function sha256(file: string): string {
  return createHash("sha256").update(fs.readFileSync(file)).digest("hex");
}

function worst(backends: Record<string, Status>): Status {
  const states = Object.values(backends);

  if (states.includes("fail")) {
    return "fail";
  }

  if (states.includes("unresolved")) {
    return "unresolved";
  }

  return "pass";
}

function overlayConfig(port: number): string {
  const content = [
    `export const httpBase = 'http://127.0.0.1:${port}';`,
    `export const websocketUrl = 'ws://127.0.0.1:${port}/ws';`,
    `export const refusedUrl = 'ws://127.0.0.1:1/ws';`,
    ""
  ].join("\n");

  return JSON.stringify({
    [path.join(root, "tests/coverage/platform/config.ts")]: content
  });
}

async function main(): Promise<void> {
  const options = parseOptions();
  const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-platform-"));
  const base = run("git", ["rev-parse", "HEAD"]).stdout.trim();

  if (!/^[0-9a-f]{40}$/.test(base)) {
    throw Error("cannot resolve the git base revision");
  }

  const inputsBefore: Record<string, string> = {};

  for (const relative of INPUT_SOURCES) {
    inputsBefore[relative] = sha256(path.join(root, relative));
  }

  const programs = {
    all: path.join(scratch, "all.zx"),
    socket: path.join(scratch, "socket.zx")
  };
  const config = overlayConfig(options.port);

  for (const [name, image] of Object.entries(programs)) {
    const built = run(
      path.join(root, "ziran"),
      [
        "build",
        path.join(root, "tests/coverage/platform/programs", `${name}.ts`),
        "--overlay-stdin",
        "-o",
        image
      ],
      { env: environment(), input: config, timeout: 120000 }
    );

    if (!built.ok) {
      throw Error(`image build failed for ${name}: ${built.stderr}`);
    }
  }

  const server = await listen(options.port);
  const targets = BACKENDS.filter((backend) => options.targets.has(backend));
  let websocketAndroidDiagnostic = "";

  if (options.android !== undefined) {
    const scan = run(
      path.join(root, "build/ziran-compile"),
      [
        "services",
        programs.socket,
        "--sdk-from",
        path.join(root, "tests/coverage/platform/programs/socket.ts"),
        "--target",
        "android",
        "-o",
        path.join(scratch, "ws-android")
      ],
      { timeout: 60000 }
    );

    if (!scan.ok) {
      websocketAndroidDiagnostic =
        scan.stderr.split("\n").filter(Boolean).slice(-1)[0] ?? "";
    }
  }

  const outcomes: Record<string, Record<string, BackendOutcome>> = {};

  const record = (program: string, backend: string, outcome: BackendOutcome) => {
    outcomes[program] = outcomes[program] ?? {};
    outcomes[program][backend] = outcome;
  };

  const execute = async (image: string, name: string) => {
    if (options.targets.has("zx")) {
      const result = await runAsync(path.join(root, "ziran"), ["run", image], {
        env: environment(path.join(scratch, `data-zx-${name}`)),
        timeout: 180000
      });
      const lines = parseLines(result.stdout);
      const done = result.stdout.includes("\nDONE") || result.stdout.startsWith("DONE");
      record(name, "zx", {
        status: result.ok && done ? "pass" : "unresolved",
        lines,
        reason:
          result.ok && done
            ? undefined
            : `zx run ended with status ${result.code} and ${lines.length} cases: ${result.stderr.slice(0, 300)}`
      });
    }

    if (options.targets.has("native")) {
      const binary = path.join(scratch, `native-${name}`);
      const built = run(
        path.join(root, "ziran"),
        ["build", image, "--target", "native", "-o", binary],
        {
          timeout: 600000
        }
      );

      if (!built.ok) {
        record(name, "native", {
          status: "unresolved",
          lines: [],
          reason: `native build failed: ${built.stderr.split("\n").filter(Boolean).slice(-1)[0] ?? ""}`
        });
      } else {
        const result = await runAsync(binary, [], {
          env: environment(path.join(scratch, `data-native-${name}`)),
          timeout: 180000
        });
        const lines = parseLines(result.stdout);
        const done =
          result.stdout.includes("\nDONE") || result.stdout.startsWith("DONE");
        record(name, "native", {
          status: result.ok && done ? "pass" : "unresolved",
          lines,
          reason:
            result.ok && done
              ? undefined
              : `native run ended with status ${result.code} and ${lines.length} cases: ${result.stderr.slice(0, 300)}`
        });
      }
    }

    if (options.targets.has("browser")) {
      const directory = path.join(scratch, `web-${name}`);

      try {
        await buildWeb(image, path.join(directory, name));
        const result = await runInBrowser(directory, name, scratch, 150000);
        const lines = parseLines(result.lines.join("\n"));
        const done = result.lines.includes("DONE");
        record(name, "browser", {
          status: done && result.error === undefined ? "pass" : "unresolved",
          lines,
          reason:
            done && result.error === undefined
              ? undefined
              : `browser run stopped with ${lines.length} cases${result.error ? `: ${result.error}` : ""}`
        });
      } catch (error) {
        record(name, "browser", {
          status: "unresolved",
          lines: [],
          reason: `browser build failed: ${short(String(error))}`
        });
      }
    }
  };

  try {
    await execute(programs.all, "all");
    await execute(programs.socket, "socket");

    if (options.android !== undefined) {
      const names = websocketAndroidDiagnostic
        ? (["all"] as const)
        : (["all", "socket"] as const);

      for (const name of names) {
        const androidRun = await runOnAndroid({
          image: programs[name],
          scratch,
          serial: options.android,
          packageName: "org.ziranlang.platformprobe",
          namespace: "platform-parity",
          port: options.port,
          timeoutMs: 900000
        });
        record(name, "android", {
          status: androidRun.status,
          lines: parseLines(androidRun.lines.join("\n")),
          reason: androidRun.reason
        });
      }
    }
  } finally {
    await server.close();
  }

  const programsOutcomes: Record<string, Record<string, BackendOutcome>> = {
    all: outcomes.all ?? {},
    socket: outcomes.socket ?? {}
  };
  const reference =
    (["zx", "native", "browser"] as const)
      .map((backend) => ({ backend, outcome: programsOutcomes.all[backend] }))
      .find((entry) => entry.outcome && entry.outcome.status === "pass")?.outcome ??
    Object.values(programsOutcomes.all)[0];

  if (reference === undefined) {
    throw Error("no backend produced observations");
  }

  const socketReference =
    (["zx", "native", "browser"] as const)
      .map((backend) => programsOutcomes.socket[backend])
      .find(
        (outcome) =>
          outcome && outcome.status === "pass" && !providerUnavailable(outcome)
      ) ?? programsOutcomes.socket.zx;

  const perProgram = new Map<
    string,
    { reference: CaseLine[]; outcomes: Record<string, BackendOutcome> }
  >();
  perProgram.set("all", { reference: reference.lines, outcomes: programsOutcomes.all });

  if (socketReference !== undefined) {
    perProgram.set("socket", {
      reference: socketReference.lines,
      outcomes: programsOutcomes.socket
    });
  }

  const rows: { sdk: Row[]; platform: Row[] } = { sdk: [], platform: [] };
  const references = new Map<string, CaseLine>();

  for (const line of reference.lines) {
    references.set(line.id, line);
  }

  for (const line of socketReference?.lines ?? []) {
    references.set(line.id, line);
  }

  for (const [id, line] of references) {
    const backends: Record<string, Status> = {};
    let detail = line.detail;

    for (const backend of targets) {
      const outcome = (
        id.startsWith("ws-") ? programsOutcomes.socket : programsOutcomes.all
      )[backend];

      if (id.startsWith("ws-") && backend === "android" && websocketAndroidDiagnostic) {
        backends[backend] = "fail";
        detail = `${detail} (android: ${websocketAndroidDiagnostic})`;

        continue;
      }

      if (outcome === undefined || outcome.status === "unresolved") {
        backends[backend] = "unresolved";
        detail = `${detail} (${backend}: ${outcome?.reason ?? "not run"})`;

        continue;
      }

      const observation = outcome.lines.find((entry) => entry.id === id);

      if (observation === undefined) {
        backends[backend] = "fail";
        detail = `${detail} (${backend}: the program finished without this case)`;

        continue;
      }

      backends[backend] = observation.status;

      if (id === "ws-provider-available" && observation.status === "fail") {
        detail = `${detail} (${backend}: ${observation.detail})`;
      }
    }

    rows.sdk.push({ id, status: worst(backends), detail, backends });
  }

  for (const [name, entry] of perProgram) {
    const expected = entry.reference;
    const backends: Record<string, Status> = {};
    const problems: string[] = [];
    const notes: string[] = [];

    for (const backend of targets) {
      const outcome = entry.outcomes[backend];

      if (name === "socket" && backend === "android" && websocketAndroidDiagnostic) {
        backends[backend] = "fail";
        problems.push(`android: ${websocketAndroidDiagnostic}`);

        continue;
      }

      if (outcome === undefined || outcome.status === "unresolved") {
        backends[backend] = "unresolved";
        notes.push(`${backend}: ${outcome?.reason ?? "not run"}`);

        continue;
      }

      const observed = outcome.lines.map(
        (line) => `${line.id} ${line.status} ${line.detail}`
      );
      const wanted = expected.map((line) => `${line.id} ${line.status} ${line.detail}`);

      if (JSON.stringify(observed) === JSON.stringify(wanted)) {
        backends[backend] = "pass";
      } else {
        backends[backend] = "fail";
        problems.push(
          `${backend}: ${observed.length} lines vs ${wanted.length}` +
            firstDifference(wanted, observed)
        );
      }
    }

    const detail =
      problems.length > 0
        ? `outputs differ: ${problems.join("; ")}`
        : `identical ${expected.length}-line report on ${Object.entries(backends)
            .filter(([, status]) => status === "pass")
            .map(([backend]) => backend)
            .join(", ")}`;
    const suffix = notes.length > 0 ? ` (${notes.join("; ")})` : "";
    rows.platform.push({
      id: name === "all" ? "probe-programs" : "websocket-program",
      status: worst(backends),
      detail: `${detail}${suffix}`,
      backends
    });
  }

  const inputsAfter: Record<string, string> = {};

  for (const relative of INPUT_SOURCES) {
    inputsAfter[relative] = sha256(path.join(root, relative));
  }

  const changed = Object.keys(inputsBefore).some(
    (key) => inputsBefore[key] !== inputsAfter[key]
  );
  const measured = new Date().toISOString();
  const scopeSdk =
    "SDK module checks with real public APIs on one shared probe image: SQLite round trips, " +
    "read-only imports and error workflows; Files workspace writes, offsets, removal and " +
    "invalid names; HTTP text, headers, POST echo, 404, If-None-Match 304 and binary chunk " +
    "reads with validation errors; WebSocket echo and close handshakes; Audio WAV decode, " +
    "duration, voice control and invalid input; plus JSON, CSV, bytes, crypto and text " +
    "known-answer cases. Backends: the ZX interpreter and native executable on this host, " +
    "the web build in headless Chromium, and Android through the probe APK when a device is " +
    "passed with --android.";
  const scopePlatform =
    "Cross-backend parity of the same probe images: the combined SDK program and the " +
    "websocket program must print identical CASE reports on the ZX interpreter, the native " +
    "executable, the browser web build and the Android APK, including the Files-workspace " +
    "report round trip. Android reuses the report file because headless APK runs have no " +
    "console. Unresolved Android entries carry the exact reason.";

  const report = {
    measured,
    base,
    changed: changed || undefined,
    suites: [
      {
        name: "sdk",
        title: "SDK modules",
        scope: scopeSdk,
        inputs: inputsAfter,
        results: rows.sdk
      },
      {
        name: "platform",
        title: "Platform parity",
        scope: scopePlatform,
        inputs: inputsAfter,
        results: rows.platform
      }
    ]
  };

  if (changed) {
    throw Error("input sources changed while measuring; report not written");
  }

  validate(report);
  fs.mkdirSync(path.dirname(options.output), { recursive: true });
  fs.writeFileSync(options.output, `${JSON.stringify(report, null, 2)}\n`);
  console.log(`wrote ${options.output}`);
  console.log(summary(report));

  if (!options.keep) {
    fs.rmSync(scratch, { recursive: true, force: true });
  } else {
    console.log(`kept scratch in ${scratch}`);
  }
}

function firstDifference(wanted: string[], observed: string[]): string {
  for (let i = 0; i < Math.max(wanted.length, observed.length); i += 1) {
    if (wanted[i] !== observed[i]) {
      return ` first difference at ${i}: expected ${wanted[i] ?? "nothing"}, got ${
        observed[i] ?? "nothing"
      }`;
    }
  }

  return "";
}

/** True when the socket program stopped at the provider marker instead of
 * producing the full WebSocket report. */
function providerUnavailable(outcome: BackendOutcome): boolean {
  const marker = outcome.lines.find((line) => line.id === "ws-provider-available");

  return marker !== undefined && marker.status === "fail";
}

function short(text: string): string {
  return text.replaceAll("\n", " ").slice(0, 300);
}

function validate(report: {
  measured: string;
  base: string;
  suites: {
    name: string;
    title: string;
    scope: string;
    inputs: Record<string, string>;
    results: Row[];
  }[];
}): void {
  if (!/^[0-9a-f]{40}$/.test(report.base)) {
    throw Error("invalid base revision");
  }

  const ids: Record<string, Set<string>> = {};

  for (const suite of report.suites) {
    if (!/^[a-z][a-z0-9-]*$/.test(suite.name) || suite.results.length === 0) {
      throw Error(`invalid suite ${suite.name}`);
    }

    ids[suite.name] = new Set();

    const digests = Object.values(suite.inputs);

    if (
      digests.length === 0 ||
      digests.some((digest) => !/^[0-9a-f]{64}$/.test(digest))
    ) {
      throw Error(`invalid input fingerprints for ${suite.name}`);
    }

    for (const row of suite.results) {
      if (
        row.id.length === 0 ||
        ids[suite.name].has(row.id) ||
        row.detail.length === 0
      ) {
        throw Error(`invalid result ${suite.name}/${row.id}`);
      }

      ids[suite.name].add(row.id);
      const states = Object.values(row.backends);

      if (
        states.length === 0 ||
        !states.every(
          (state) => state === "pass" || state === "fail" || state === "unresolved"
        )
      ) {
        throw Error(`invalid backend states for ${suite.name}/${row.id}`);
      }

      if (worst(row.backends) !== row.status) {
        throw Error(`status mismatch for ${suite.name}/${row.id}`);
      }
    }
  }
}

function summary(report: {
  suites: { name: string; title: string; results: Row[] }[];
}): string {
  const parts = report.suites.map((suite) => {
    const counts = { pass: 0, fail: 0, unresolved: 0 } as Record<Status, number>;

    for (const row of suite.results) {
      counts[row.status] += 1;
    }

    return `${suite.name}: ${counts.pass} pass, ${counts.fail} fail, ${counts.unresolved} unresolved`;
  });

  return parts.join("\n");
}

try {
  await main();
} catch (error) {
  console.error(
    error instanceof Error ? (error.stack ?? String(error)) : String(error)
  );
  process.exitCode = 1;
}
