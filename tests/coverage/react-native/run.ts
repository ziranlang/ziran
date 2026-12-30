import { pictureCases } from "./pictures.ts";
import { transferCases } from "./transfer.ts";
import { panCases } from "./pan.ts";
import { inherited } from "./bases.ts";
import { aliases, own } from "./aliases.ts";
import { cascade } from "./style-cascade.ts";
import { presses } from "./presses.ts";
import { listCases } from "./lists.ts";
import { controlCases } from "./controls.ts";
import { modalCases } from "./modal.ts";
import { replacedCases } from "./replaced.ts";
import { plainCases } from "./plain-props.ts";
import { measureCases } from "./measures.ts";
import { lookCases } from "./looks.ts";
import { methodCases } from "./methods.ts";
import { shapeCases } from "./shapes.ts";
import { feedbackCases } from "./feedback.ts";
import { movingCases } from "./moving.ts";
import { noticeCases } from "./notices.ts";
import { logCases } from "./logs.ts";
import { appearCases } from "./appear.ts";
import { surroundCases } from "./surround.ts";
import { askOf, phoneCases } from "./phone.ts";
import { structureCases } from "./structure.ts";
import { tapCases } from "./taps.ts";
import { witnessed } from "./witnesses.ts";
import { retention } from "./retention.ts";
import { interaction } from "./interaction.ts";
import { editing } from "./editing.ts";
import { navigation } from "./navigation.ts";
import { accessibility } from "./accessibility.ts";
import { keyboard } from "./keyboard.ts";
import { pictures } from "./image-requests.ts";
import { imageServer } from "./image-server.ts";
import { events } from "./events.ts";
import { targetCases } from "./targets.ts";
import { strict as assert } from "node:assert";
import { createHash } from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import { execFileSync, spawn } from "node:child_process";
import { buildCompiler, compilerBuild } from "../compiler.ts";
import { root } from "../components/browser.ts";
import { animated } from "./animated.ts";
import { elements } from "./elements.ts";
import { hooks } from "./hooks.ts";
import { layout } from "./layout.ts";
import { notifications } from "./notifications.ts";
import { platform } from "./platform.ts";
import { services } from "./services.ts";
import { values } from "./values.ts";

const here = import.meta.dirname;

/* Run the probe in a window of its own virtual display and message bus. */
async function windowed(env: NodeJS.ProcessEnv) {
  const own: NodeJS.ProcessEnv = {
    ...env,
    ZIRAN_ROOT: root,
    BUILD_DIR: compilerBuild,
    HARMONY_DESKTOP_RECOVERY: "0",
    LIBGL_ALWAYS_SOFTWARE: "1"
  };
  for (const name of ["WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"]) {
    delete own[name];
  }
  delete own.DISPLAY;
  const screen = ["-screen", "0", "1000x800x24", "-nolisten", "tcp"];
  const display = spawn("Xvfb", ["-displayfd", "3", ...screen], {
    env: own,
    stdio: ["ignore", "ignore", "ignore", "pipe"]
  });
  try {
    own.DISPLAY = await new Promise<string>((ready, fail) => {
      display.once("error", fail);
      display.once("exit", () => fail(Error("The virtual display did not start")));
      display.stdio[3]!.once("data", (data) => ready(":" + String(data).trim()));
    });
    const compiler = path.join(compilerBuild, "ziran-compile");
    const probe = path.join(here, "probe.tsx");
    const run = ["--", "stdbuf", "-oL", compiler, "run", probe];
    const app = spawn("dbus-run-session", run, { cwd: root, env: own, detached: true });
    let output = "";
    let errors = "";
    try {
      await new Promise<void>((done, fail) => {
        // The compiler may rebuild the graphical runner before the probe starts.
        let started = false;
        let limit = setTimeout(done, 300000);
        const finish = () => {
          clearTimeout(limit);
          done();
        };
        app.once("error", fail);
        app.once("exit", finish);
        app.stderr.on("data", (data) => (errors += data));
        app.stdout.on("data", (data) => {
          output += data;
          // A busy computer may take long for all cases, but not for one of them.
          started ||= /^case /m.test(output);
          if (started) {
            clearTimeout(limit);
            limit = setTimeout(done, 90000);
          }
          if (/^complete$/m.test(output)) {
            finish();
          }
        });
      });
    } finally {
      if (app.exitCode === null) {
        process.kill(-app.pid!, "SIGTERM");
      }
    }
    return { output, errors };
  } finally {
    display.kill();
  }
}

type Result = { feature: string; status: "pass" | "fail" };

/* A name passes once cases cover each of its members: an export such as Easing, a type
 * such as EdgeInsetsValue, and a component with all its properties. */
function namespaces(features: { id: string; category: string }[], results: Result[]) {
  const status = new Map<string, Result["status"]>();
  for (const { feature, status: outcome } of results) {
    if (status.get(feature) !== "fail") {
      status.set(feature, outcome);
    }
  }
  const groups = new Map<string, { id: string }[]>();
  for (const feature of features) {
    const [owner, member] = feature.id.split(".");
    if (member) {
      groups.set(owner, [...(groups.get(owner) ?? []), feature]);
    }
  }
  return features
    .filter((feature) => !feature.id.includes("."))
    .flatMap(({ id }) => {
      const members = [
        ...(groups.get(id) ?? []),
        ...(groups.has(id) ? [] : (groups.get(`${id}Props`) ?? []))
      ];
      const covered = members.filter((member) => status.has(member.id));
      if (!members.length || covered.length < members.length || status.has(id)) {
        return [];
      }
      const passed = covered.filter(
        (member) => status.get(member.id) === "pass"
      ).length;
      const outcome = passed === members.length ? ("pass" as const) : ("fail" as const);
      return [
        {
          id: `${id}: all members`,
          feature: id,
          expected: [`${members.length} members match`],
          actual: [`${passed} members match`],
          status: outcome,
          backends: { native: outcome }
        }
      ];
    });
}

/* A type that is a choice of words has to allow the same ones. */
function unions(features: { id: string }[]) {
  const real: Record<string, string[]> = JSON.parse(
    fs.readFileSync(path.join(here, "aliases.json"), "utf8")
  );
  const mine = aliases(own, Object.keys(real));
  const known = new Set(features.map((feature) => feature.id));
  return Object.entries(real)
    .filter(([id]) => known.has(id))
    .map(([id, words]) => {
      const expected = words.join(" | "),
        actual = mine[id]?.join(" | ") ?? "not such a type",
        status = expected === actual ? ("pass" as const) : ("fail" as const);
      return {
        id: `${id}: words`,
        feature: id,
        expected: [expected],
        actual: [actual],
        status,
        ...(status === "fail" ? { detail: `expected ${expected}, got ${actual}` } : {}),
        backends: { native: status }
      };
    });
}

/* A property that the module itself lists as ignored fails until it has an effect. */
export function ignored(features: { id: string }[], results: { feature: string }[]) {
  const header = path.join(root, "modules/react/native_ignored.h");
  const types = [...fs.readFileSync(header, "utf8").matchAll(/"((?:[^"\\]|\\.)*)"/g)]
    .map((part) => part[1].replaceAll('\\"', '"').replaceAll("\\n", "\n"))
    .join("");
  const names = (union: string, all: Record<string, string>): string[] =>
    union.split("|").flatMap((part) => {
      const name = part.trim();
      return name.startsWith('"') ? [name.slice(1, -1)] : names(all[name], all);
    });
  const shared: Record<string, string> = Object.fromEntries(
    [...types.matchAll(/^type (\w+) = ([^;]*);/gm)].map(([, name, union]) => [
      name,
      union
    ])
  );
  const known = new Set(features.map((feature) => feature.id));
  const measured = new Set(results.map((result) => result.feature));
  const list = types.slice(types.indexOf("{", types.indexOf("JSXIgnored")) + 1);
  return [...list.matchAll(/(\w+): ([^;]*);/g)].flatMap(([, component, union]) =>
    names(union, shared)
      .map((name) => `${component}Props.${name}`)
      .filter((feature) => known.has(feature) && !measured.has(feature))
      .map((feature) => ({
        id: `${feature}: effect`,
        feature,
        expected: ["has its effect"],
        actual: ["has no effect yet"],
        status: "fail" as const,
        detail: "The property is accepted without effect. The compiler warns about it.",
        backends: { native: "fail" as const }
      }))
  );
}

/** What android/own.py asked a phone, as long as the sources it tried are the same. */
function onPhone() {
  const file = path.join(here, "android/own.json");
  if (!fs.existsSync(file)) {
    return [];
  }
  const own = JSON.parse(fs.readFileSync(file, "utf8"));
  const hash = createHash("sha256");
  for (const name of ["native_platform.h", "native_status.h"]) {
    hash.update(fs.readFileSync(path.join(root, "modules/react", name)));
  }
  if (hash.digest("hex") !== own.sources) {
    return [];
  }
  // Android measures in 32-bit numbers.
  const told = (value: unknown) =>
    JSON.stringify(typeof value === "number" ? Math.fround(value) : value);
  return own.names.map((feature: string, i: number) => {
    const expected = told(own.wanted[i]),
      actual = told(own.answers[i]);
    const status = actual === expected ? ("pass" as const) : ("fail" as const);
    return {
      id: `${feature} on ${own.phone}`,
      feature,
      expected: [expected],
      actual: [actual],
      status,
      backends: { native: status }
    };
  });
}

export async function reactNative(
  reference: {
    sources: { version: string }[];
    features: { id: string; category: string }[];
  },
  env: NodeJS.ProcessEnv
) {
  buildCompiler();
  const runner = path.join(compilerBuild, "ziran-ui");
  execFileSync("make", ["-s", "-j4", `BUILD_DIR=${compilerBuild}`, runner], {
    cwd: root,
    env,
    stdio: ["ignore", "ignore", "inherit"]
  });
  const recorded = JSON.parse(
    fs.readFileSync(path.join(here, "expected.json"), "utf8")
  );
  assert.equal(recorded.version, reference.sources[0].version);
  const cases = [
    ...values({}),
    ...animated({}),
    ...keyboard({}, []),
    ...platform({}),
    ...services({}, () => ({})),
    ...notifications({}),
    ...hooks({}, []),
    ...elements(() => ({}), {}),
    ...pictures(() => []),
    ...pictureCases(() => ({})),
    ...transferCases(() => []),
    ...panCases(() => {
      throw Error("No host");
    }),
    ...cascade(() => undefined),
    ...presses(() => {
      throw Error("No host");
    }),
    ...retention(() => {
      throw Error("No host");
    }),
    ...listCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      },
      {}
    ),
    ...controlCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...modalCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...replacedCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...plainCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...measureCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...lookCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...methodCases(
      () => ({}),
      () => ({ x: 0, y: 0 }),
      () => 0,
      () => null
    ),
    ...shapeCases({}, ""),
    ...feedbackCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...movingCases(
      {},
      () => null,
      () => {
        throw Error("No host");
      }
    ),
    ...noticeCases({}, () => {
      throw Error("No host");
    }),
    ...logCases({}, () => {
      throw Error("No host");
    }),
    ...appearCases(
      {},
      () => null,
      "",
      () => {
        throw Error("No host");
      }
    ),
    ...surroundCases(
      {},
      () => null,
      () => ({}),
      () => {
        throw Error("No host");
      },
      () => {
        throw Error("No host");
      }
    ),
    ...phoneCases(
      {},
      askOf({}),
      () => null,
      () => ({})
    ),
    ...structureCases(
      {},
      () => null,
      () => ({}),
      () => null
    ),
    ...tapCases(() => {
      throw Error("No host");
    }),
    ...interaction(() => ({})),
    ...editing(() => []),
    ...navigation(() => -1),
    ...accessibility(() => ({})),
    ...targetCases(() => []),
    ...events(() => []),
    ...layout(() => ({}))
  ];
  assert.deepEqual(
    Object.keys(recorded.cases),
    cases.map((item) => item.id),
    "Record the reference again after changing a case"
  );
  const server = await imageServer();
  const { output, errors } = await windowed({
    ...env,
    RN_IMAGE_ORIGIN: server.origin
  }).finally(server.close);
  const measured = new Map<string, string>(
    output
      .split("\n")
      .filter((line) => line.startsWith("case "))
      .map((line) => JSON.parse(line.slice(5)))
  );
  if (!measured.size) {
    throw Error(`The probe did not run: ${errors.slice(0, 2000)}`);
  }
  // The probe reports callbacks. Pair them with the actual HTTP requests.
  for (const [name, hits] of server.seen) {
    const id = `${name} request`;
    const log = measured.get(id);
    if (log?.startsWith("[")) {
      measured.set(id, JSON.stringify([hits, JSON.parse(log)]));
    }
  }
  // Some cases also check what React Native does without a declaration.
  const known = new Set(reference.features.map((feature) => feature.id));
  const unnamed = cases.filter(
    ({ id, covers }) =>
      !covers.some((feature) => known.has(feature)) &&
      measured.get(id) !== recorded.cases[id]
  );
  if (unnamed.length) {
    const ids = unnamed.map(({ id }) => id).join(", ");
    throw Error(`These cases differ and name no feature of the list: ${ids}`);
  }
  const results = cases.flatMap(({ id, covers }) =>
    [...new Set(covers)]
      .filter((feature) => known.has(feature))
      .map((feature) => {
        const expected = recorded.cases[id];
        const actual = measured.get(id) ?? "the probe stopped before this case";
        const status = actual === expected ? ("pass" as const) : ("fail" as const);
        return {
          id: covers.length > 1 ? `${id}: ${feature}` : id,
          feature,
          expected: [expected],
          actual: [actual],
          status,
          ...(status === "fail"
            ? { detail: `expected ${expected}, got ${actual}` }
            : {}),
          backends: { native: status }
        };
      })
  );
  results.push(...onPhone());
  results.push(...ignored(reference.features, results));
  results.push(...inherited(reference.features, results));
  results.push(...unions(reference.features));
  results.push(...witnessed(reference.features, results));
  return [...results, ...namespaces(reference.features, results)];
}
