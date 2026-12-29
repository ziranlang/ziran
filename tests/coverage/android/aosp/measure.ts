import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { freeze } from "../../freeze.ts";

const here = import.meta.dirname;
const android = path.dirname(here);
const root = path.resolve(android, "../../..");
const [suite, output] = process.argv.slice(2);
const textCallers: Record<string, string> = {
  text_utils: "TextOperations",
  text_classification: "TextClassification"
};
const valueSuites = [
  "measure_units",
  "rs_vectors",
  "sparse_arrays",
  "sparse_objects",
  "print_attributes",
  "health_units",
  "graphics_geometry",
  "float_geometry",
  "rfc822",
  "segments",
  "text_boundaries",
  "splitter",
  "spans"
];
const suites = [
  "framework",
  "camera",
  "versions",
  ...valueSuites,
  ...Object.keys(textCallers),
  "framework_dispatch",
  "dispatch",
  "boot_dispatch",
  "xml_dispatch",
  "libcore",
  "libraries",
  "utilities",
  "streams",
  "archives",
  "data",
  "arithmetic",
  "boxed",
  "heap_buffers",
  "blocks",
  "exceptions",
  "collections",
  "types",
  "fields"
];
if (!suites.includes(suite) || !output) {
  throw Error(
    `Usage: node tests/coverage/android/aosp/measure.ts ${suites.join("|")} FILE`
  );
}
const relocated = ["arithmetic", "boxed", "heap_buffers"].includes(suite);
const sdkDispatch = suite === "dispatch";
const jarClasspath = suite === "camera" || suite === "framework_dispatch";
const textCaller = textCallers[suite];
const sourceClasses =
  jarClasspath || suite === "versions" || valueSuites.includes(suite) || !!textCaller;
const profile =
  suite !== "framework" && !sdkDispatch ? "android-37.0-source" : "android-37.0";
const directory = fs.mkdtempSync(path.join(os.tmpdir(), "android-reference-"));
let sourceRoot = root;

function run(command: string, args: string[], input?: string) {
  return execFileSync(command, args, {
    input,
    cwd: root,
    timeout: 180000,
    maxBuffer: 16 << 20,
    encoding: "utf8",
    env: { ...process.env, ZIRAN_ROOT: sourceRoot, ZIRAN_JAVA_ENUM_SDK: profile }
  });
}

type Probe = { ids: string[]; output: string };
try {
  const frozen = freeze("java", root, directory, run, {
    androidSdk: ["streams", "archives", "data"].includes(suite) ? "archives" : true
  });
  sourceRoot = frozen.sourceRoot;
  const patched = suite !== "framework";
  const builders: Record<string, string> = {
    arithmetic: "arithmetic.py",
    boxed: "boxed.py",
    heap_buffers: "heap_buffers.py",
    types: "boot_types.py",
    fields: "object_fields.py",
    blocks: "blocks.py",
    camera: "camera_keys.py",
    versions: "versions.py",
    framework_dispatch: "framework_dispatch.py",
    dispatch: "../callbacks/dispatch_reference.py",
    boot_dispatch: "boot_dispatch.py",
    xml_dispatch: "xml_dispatch.py",
    framework: "reference.py"
  };
  const builder = textCaller
    ? "text_utils.py"
    : valueSuites.includes(suite)
      ? `${suite}.py`
      : (builders[suite] ?? "libcore.py");
  const libcore = builder === "libcore.py";
  const inputs = [
    "aosp/measure.ts",
    "aosp/reference.py",
    "run.py",
    "pin.json",
    "sleep-host/linkage.py"
  ];
  if (patched && !sdkDispatch) {
    inputs.push(`aosp/${builder}`);
  }
  if (suite.endsWith("dispatch")) {
    inputs.push(
      "callbacks/dispatch_reference.py",
      "callbacks/generate.py",
      "java-types/java_types.py",
      "java-types/bootstrap.py",
      "java-types/functions.py"
    );
    if (suite === "xml_dispatch" || suite === "framework_dispatch") {
      inputs.push("aosp/boot_dispatch.py");
    }
    if (suite === "framework_dispatch") {
      inputs.push("aosp/xml_dispatch.py");
    }
    if (sdkDispatch) {
      inputs.push("SdkProbeLoader.java", "java-types/JavaTypeLoader.java");
    }
  }
  if (libcore) {
    inputs.push("aosp/orders.py");
  }
  if (relocated) {
    inputs.push("aosp/libcore.py", "aosp/orders.py");
  }
  if (suite === "types") {
    inputs.push("java-types/java_types.py", "java-types/bootstrap.py");
  }
  if (valueSuites.includes(suite)) {
    inputs.push("aosp/value_classes.py");
  }
  if (suite === "float_geometry") {
    inputs.push("aosp/graphics_geometry.py");
  }
  if (suite === "spans") {
    inputs.push("aosp/SpanSelection.java");
  }
  if (textCaller) {
    inputs.push(`aosp/${textCaller}.java`);
  }
  if (!patched) {
    inputs.push("PackedColor.java", "ViewSizing.java", "BleConfiguration.java");
  }
  frozen.addArtifacts(
    Object.fromEntries(inputs.map((file) => [file, path.join(android, file)]))
  );
  if (suite === "arithmetic") {
    frozen.addArtifacts({
      "java/mathCalls.ts": path.join(android, "../java/mathCalls.ts")
    });
  }
  if (suite === "boxed" || suite === "heap_buffers") {
    const fixtures =
      suite === "boxed" ? ["wrappers.ts"] : ["buffers.ts", "nioViews.ts"];
    frozen.addArtifacts(
      Object.fromEntries(
        fixtures.map((file) => [`java/${file}`, path.join(android, "../java", file)])
      )
    );
  }
  if (suite === "data") {
    frozen.addArtifacts({
      "java/properties.ts": path.join(android, "../java/properties.ts"),
      "java/archives.ts": path.join(android, "../java/archives.ts")
    });
  }
  if (suite === "fields") {
    frozen.addArtifacts({
      "java/descriptors.tsv": path.join(android, "../java/descriptors.tsv"),
      "java/descriptors.ts": path.join(android, "../java/descriptors.ts")
    });
  }
  if (suite === "exceptions") {
    frozen.addArtifacts({
      "java/throwables.tsv": path.join(android, "../java/throwables.tsv")
    });
  }
  const classes = path.join(directory, "classes");
  const patch = path.join(directory, "patch");
  const libraries = suite === "libraries";
  const pattern = libraries
    ? /^(java\.(sql|beans)|javax\.xml|org\.xml)\./
    : suite === "streams"
      ? /^java\.(io|util|nio)\./
      : /^java\.(time|util|io|math|net|text)\./;
  const result = JSON.parse(
    run(
      "python3",
      [
        "-B",
        path.join(here, builder),
        ...(sdkDispatch ? ["--prepare"] : []),
        directory,
        ...(libcore || textCaller ? [suite] : [])
      ],
      suite === "data"
        ? JSON.stringify([
            ...(await import("../../java/properties.ts")).properties,
            ...(await import("../../java/archives.ts")).archives
          ])
        : suite === "boxed"
          ? JSON.stringify((await import("../../java/wrappers.ts")).wrappers)
          : suite === "heap_buffers"
            ? JSON.stringify([
                ...(await import("../../java/buffers.ts")).buffers,
                ...(await import("../../java/nioViews.ts")).nioViews
              ])
            : libcore
              ? JSON.stringify(
                  (await import("../../java/methods.ts")).methods.filter((t) =>
                    suite === "exceptions"
                      ? t.id.startsWith("throwable-")
                      : pattern.test(t.api ?? "")
                  )
                )
              : suite === "fields"
                ? JSON.stringify(
                    (await import("../../java/descriptors.ts")).descriptors
                  )
                : suite === "arithmetic"
                  ? JSON.stringify((await import("../../java/mathCalls.ts")).mathCalls)
                  : undefined
    )
  );
  function referenceArgs(name: string): string[] {
    if (!patched || sourceClasses) {
      return [];
    }
    const modules = result.modules.flatMap((target: string) => {
      let folder = patch;
      if (libraries || suite === "exceptions" || suite === "fields") {
        folder = path.join(patch, target);
      }
      if (suite === "utilities") {
        folder = path.join(
          patch,
          name.startsWith("ArrayProbe") ? "arrays" : "utilities"
        );
      }
      return ["--patch-module", `${target}=${folder}`];
    });
    return suite === "data"
      ? ["--add-modules", "java.xml", "--add-reads", "java.base=java.xml", ...modules]
      : modules;
  }
  const probes: Record<string, Probe> = result.probes;
  const folders =
    patched && !sourceClasses && !sdkDispatch ? [classes, patch] : [classes];
  const classpath = jarClasspath ? [classes, result.jar].join(path.delimiter) : classes;
  const commands = result.commands;
  delete result.commands;
  if (jarClasspath || sdkDispatch) {
    frozen.addArtifacts({ "android.jar": result.jar });
    delete result.jar;
  }
  if (relocated) {
    folders.push(path.join(directory, "sdk"));
  }
  for (const folder of folders) {
    const files = fs
      .readdirSync(folder, { recursive: true, encoding: "utf8" })
      .filter((file) => file.endsWith(".class"))
      .sort();
    frozen.addArtifacts(
      Object.fromEntries(
        files.map((file) => [
          path.relative(directory, path.join(folder, file)),
          path.join(folder, file)
        ])
      )
    );
  }
  const ids = Object.values(probes).flatMap((probe) => probe.ids);
  if (!ids.length || new Set(ids).size !== ids.length) {
    throw Error("Empty or duplicate reference IDs");
  }
  // As in behavior.ts, validate live build inputs before using only the frozen
  // compiler and runtime. finish() rechecks imports and every linked artifact.
  frozen.verifyInputs();
  console.log("Build inputs verified. Linking frozen batches.");
  const batches = Object.entries(probes).map(([name, probe]) => {
    const source = path.join(
      textCaller ? here : patched ? directory : android,
      `${name}.java`
    );
    const image = path.join(directory, `${name}.zx`);
    run(frozen.compiler, ["source", source, "-o", image]);
    // The shared linker reuses its output path for each batch.
    const binary = path.join(directory, `${name}.native`);
    fs.renameSync(frozen.native(image), binary);
    frozen.addArtifacts({
      [`${name}.zx`]: image,
      [`${name}.native`]: binary,
      ...(patched ? { [`${name}.java`]: source } : {}),
      ...(relocated
        ? {
            [`reference/${name}.java`]: path.join(
              directory,
              "reference",
              `${name}.java`
            )
          }
        : {})
    });
    const javaArgs = sdkDispatch
      ? commands[name]
      : [
          ...referenceArgs(name),
          "-cp",
          classpath,
          ...(suite === "text_utils" ? ["android.text.RunText"] : []),
          name
        ];
    const targets = Object.entries({
      reference: () => run("java", javaArgs),
      zx: () => run(frozen.runner, [image]),
      portable: () => run(process.execPath, [frozen.worker, image]),
      native: () => run(binary, [])
    });
    return { name, probe, targets };
  });
  const samples: Record<string, Record<string, number[]>> = {};
  for (const { name, probe, targets } of batches) {
    const timings: Record<string, number[]> = {};
    for (let round = 0; round <= 9; round++) {
      for (const [backend, execute] of targets) {
        const start = process.hrtime.bigint();
        const actual = execute();
        const elapsed = Number(process.hrtime.bigint() - start);
        if (actual !== probe.output) {
          const lines = actual.split("\n");
          const line = probe.output.split("\n").findIndex((s, i) => lines[i] !== s);
          throw Error(
            `${name} ${backend} differs at line ${line + 1} ${patched && !textCaller ? probe.ids[line] : ""}`
          );
        }
        if (round) {
          (timings[backend] ??= []).push(elapsed);
        }
      }
      targets.push(targets.shift()!);
    }
    samples[name] = timings;
    console.log(`${name} matched ${probe.ids.length} SDK IDs on all four executors`);
  }
  const { capture, ...measurement } = frozen.finish(
    batches.map(({ probe }) => probe.output)
  );
  const report = {
    suite,
    profile,
    host: `${os.platform()} ${os.release()} ${os.arch()}`,
    java: run("java", ["--version"]).trim(),
    verified: ids.length,
    ...result,
    ...measurement,
    warmups: 1,
    samples_ns: samples,
    median_ns: Object.fromEntries(
      Object.entries(samples).map(([name, targets]) => [
        name,
        Object.fromEntries(
          Object.entries(targets).map(([backend, times]) => [
            backend,
            [...times].sort((a, b) => a - b)[4]
          ])
        )
      ])
    )
  };
  fs.writeFileSync(output, JSON.stringify(report, null, 2) + "\n");
} finally {
  fs.rmSync(directory, { recursive: true, force: true });
}
