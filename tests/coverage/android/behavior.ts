// Java constant expressions, class loads and enum operations use the pinned SDK jar.
// Identical sources then run through all three ZX execution paths.
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { verifyCalls } from "./callbacks/verify.ts";
import { freeze } from "../freeze.ts";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../../..");
const directory = fs.mkdtempSync(path.join(os.tmpdir(), "ziran-android-"));
const args = process.argv.slice(2);
const enumSdk = "android-37.0";
const reportPath = args[args.indexOf("--report") + 1];
if (!args.includes("--report") || !reportPath) {
  throw Error(
    "Usage: node tests/coverage/android/behavior.ts --report FILE [--limit N] [--bluetooth [--moto] | --additional | --types | --protected | --inherited | --package-fields | --long | --enums | --java-enums | --java-types | --callbacks | --shared-callbacks | --java-callbacks | --functions] [--benchmark FILE]"
  );
}
const limit = args.includes("--limit")
  ? Number(args[args.indexOf("--limit") + 1])
  : Infinity;

let sourceRoot = root;

function run(command: string, args: string[], timeout = 120000) {
  const options = {
    cwd: root,
    env: { ...process.env, ZIRAN_ROOT: sourceRoot, ZIRAN_JAVA_ENUM_SDK: enumSdk },
    encoding: "utf8" as const,
    timeout,
    maxBuffer: 16 * 1024 * 1024
  };
  let result = spawnSync(command, args, options);
  // Make can read a partially written header while enumerating dependencies.
  // Retry only that scan. The caller still compares every captured digest.
  if (
    command === "python3" &&
    args[0] === "scripts/site_coverage.py" &&
    args[1] === "capture" &&
    args[2] === "java"
  ) {
    for (let attempt = 1; attempt <= 2; attempt++) {
      if (result.status !== 1 || !result.stderr.includes("ziran-compiler-inputs]")) {
        break;
      }
      console.warn(`Retrying Android dependency scan (${attempt}/2)`);
      Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, attempt * 1000);
      result = spawnSync(command, args, options);
    }
  }
  if (result.error || result.status !== 0) {
    throw Error(
      `${path.basename(command)}: ${result.error ?? result.stderr.replaceAll(directory, "<scratch>").slice(0, 1000)}`
    );
  }
  return result.stdout;
}

type Callback = { name: string; ids: string[]; source: string };

type Row = {
  module?: string;
  sdk_sha256?: string;
  id: string;
  name: string;
  kind: string;
  owner?: string;
  qualifiers?: string[];
  access_package?: string;
  field?: string;
  value?: string | number | boolean;
  type?: string;
  shared?: boolean;
  enum_index?: number;
  enum_names?: string[];
  member?: string;
  modifiers?: number;
  binary_only?: boolean;
  status?: string;
  backends?: Record<string, string>;
  detail?: string;
};

function assertion(row: Row, owner: string) {
  const field = `${owner}.${row.field}`;
  if (row.type === "long") {
    if (typeof row.value === "string") {
      // javac inlines the actual constant from android.jar. Comparing the
      // decimal expansion observes every bit, including the sign and low bits.
      const value = BigInt(row.value);
      if (BigInt.asIntN(64, value) !== value || String(value) !== row.value) {
        throw Error(`Invalid SDK long constant ${row.id}`);
      }
      return `"${row.value}".equals("" + ${field})`;
    }
    if (!Number.isSafeInteger(row.value)) {
      throw Error(`Inexact SDK long constant ${row.id}`);
    }
    return `${field} == ${row.value}L`;
  }
  if (row.type === "float" || row.type === "double") {
    if (row.value === "NaN") {
      return `${field} != ${field}`;
    }
    if (row.value === "Infinity") {
      return `${field} == 1.0/0.0`;
    }
    if (row.value === "-Infinity") {
      return `${field} == -1.0/0.0`;
    }
  }
  return `${field} == ${JSON.stringify(row.value)}`;
}

function enumAssertion(row: Row) {
  const owner = row.owner!;
  if (row.enum_index !== undefined) {
    return `${row.name}.ordinal() == ${row.enum_index} && "${row.field}".equals(${row.name}.name())`;
  }
  const names = row.enum_names!;
  if (row.member === "values") {
    const values = `${owner}.values()`;
    return [
      `${values} != ${values}`,
      `${values}.length == ${names.length}`,
      ...names.map((name, index) => `${values}[${index}] == ${owner}.${name}`)
    ].join(" && ");
  }
  if (row.member !== "valueOf" || !names.length) {
    throw Error(`No executable enum probe for ${row.id}`);
  }
  return names
    .map((name) => `${owner}.valueOf("${name}") == ${owner}.${name}`)
    .join(" && ");
}

function androidInputs() {
  return Object.fromEntries(
    [
      "behavior.ts",
      "constants.py",
      "pin.json",
      "run.py",
      "SdkProbeLoader.java",
      "java-types/java_types.py",
      "java-types/functions.py",
      "java-types/bootstrap.py",
      "java-types/JavaTypeLoader.java",
      "callbacks/generate.py",
      "callbacks/verify.ts",
      "callbacks/dispatch_reference.py",
      "BleHeartRate.java",
      ...(args.includes("--moto") ? ["BleConfiguration.java", "ble-reference.sh"] : [])
    ].map((name) => [
      name,
      createHash("sha256")
        .update(fs.readFileSync(path.join(root, "tests/coverage/android", name)))
        .digest("hex")
    ])
  );
}

try {
  const inputs = androidInputs();
  const inventory = path.join(directory, "inventory.json");
  const modules = path.join(directory, "enum-modules");
  run("python3", [
    "tests/coverage/android/constants.py",
    "--inventory",
    inventory,
    "--enum-modules",
    modules
  ]);
  const {
    pin,
    jar,
    rows: inventoryRows
  }: { pin: Record<string, any>; jar: string; rows: Row[] } = JSON.parse(
    fs.readFileSync(inventory, "utf8")
  );
  const bluetooth = args.includes("--bluetooth");
  const moto = args.includes("--moto");
  if (moto && (!bluetooth || args.includes("--benchmark"))) {
    throw Error("--moto requires --bluetooth without --benchmark");
  }
  const rows = bluetooth
    ? inventoryRows.filter((row) => row.name.startsWith("android.bluetooth."))
    : inventoryRows;
  if (!rows.length) {
    throw Error("Empty Android inventory");
  }
  const additional = args.includes("--additional");
  const inherited = args.includes("--inherited");
  const protectedOnly = args.includes("--protected");
  const packageFields = args.includes("--package-fields");
  const types = args.includes("--types");
  const javaEnums = args.includes("--java-enums");
  const enums = args.includes("--enums") || javaEnums;
  const longs = args.includes("--long");
  const javaTypes = args.includes("--java-types");
  const callbacks = args.includes("--callbacks");
  const sharedCallbacks = args.includes("--shared-callbacks");
  const javaCallbacks = args.includes("--java-callbacks");
  const functions = args.includes("--functions");
  const extra = javaTypes || callbacks || sharedCallbacks || javaCallbacks || functions;
  const scopes = [
    bluetooth,
    additional,
    types,
    protectedOnly,
    inherited,
    packageFields,
    longs,
    enums,
    extra
  ].filter(Boolean);
  if (scopes.length > 1) {
    throw Error("Select one Android probe scope");
  }
  const fields = rows
    .filter(
      (row) =>
        !extra &&
        row.type &&
        (!packageFields || row.access_package) &&
        (!additional || !row.access_package) &&
        (!inherited || row.qualifiers) &&
        (!longs || row.type === "long") &&
        (!additional || row.type !== "long") &&
        (!additional ||
          !row.id.startsWith("android/") ||
          !["int", "String"].includes(row.type))
    )
    .sort((a, b) => a.id.localeCompare(b.id))
    .slice(0, types || protectedOnly || enums ? 0 : limit);
  const classesToTest = rows
    .filter(
      (row) =>
        !extra &&
        !additional &&
        !packageFields &&
        !enums &&
        !longs &&
        !inherited &&
        row.modifiers !== undefined &&
        (!protectedOnly || row.binary_only)
    )
    // Exercise every namespace in the first batch, including the small packages.
    .sort(
      (a, b) =>
        Number(a.id.startsWith("android/")) - Number(b.id.startsWith("android/")) ||
        a.id.localeCompare(b.id)
    )
    .slice(0, limit - fields.length);
  const enumsToTest = rows
    .filter(
      (row) =>
        !extra &&
        !additional &&
        !packageFields &&
        !types &&
        !protectedOnly &&
        !longs &&
        !inherited &&
        (!javaEnums || row.id.startsWith("java/")) &&
        (row.enum_index !== undefined || row.enum_names)
    )
    .sort(
      (a, b) =>
        Number(a.id.startsWith("android/")) - Number(b.id.startsWith("android/"))
    )
    .slice(0, limit - fields.length - classesToTest.length);
  const candidates = [...fields, ...classesToTest, ...enumsToTest];
  const byId = new Map(rows.map((row) => [row.id, row]));
  const typeModules = path.join(directory, "modules");
  const moduleTypes: Row[] = [];
  const dispatch: { probe: Callback; selected: Row[] }[] = [];
  const functionRoot = path.join(directory, "functions");
  const callbackRoot = path.join(directory, "java-callbacks");
  let functionProbe: Callback | undefined;
  if ((!scopes.length || javaTypes || types) && candidates.length < limit) {
    const data: {
      jar: string;
      rows: { id: string; module: string; modifiers: number; sdk_sha256?: string }[];
    } = JSON.parse(
      run("python3", ["tests/coverage/android/java-types/java_types.py", directory])
    );
    if (data.jar !== jar) {
      throw Error("Different Java type reference");
    }
    for (const type of data.rows.slice(0, limit - candidates.length)) {
      const row = byId.get(type.id);
      if (!row || row.kind !== "type" || !row.id.startsWith("java/")) {
        throw Error(`Unknown type ${type.id}`);
      }
      Object.assign(row, type);
      moduleTypes.push(row);
      candidates.push(row);
    }
  }
  if (
    (!scopes.length || callbacks || sharedCallbacks || javaCallbacks || bluetooth) &&
    candidates.length < limit
  ) {
    fs.mkdirSync(callbackRoot);
    const data: {
      jar: string;
      sha256: string;
      probes: Callback[];
      modules: Record<string, string>;
    } = JSON.parse(
      run("python3", [
        "tests/coverage/android/callbacks/generate.py",
        "--probes",
        "--java-modules",
        callbackRoot,
        ...(bluetooth
          ? ["--bluetooth"]
          : javaCallbacks && !callbacks && !sharedCallbacks
            ? ["--java"]
            : [
                ...(!scopes.length || (callbacks && sharedCallbacks)
                  ? ["--all"]
                  : sharedCallbacks
                    ? ["--shared"]
                    : []),
                ...(!scopes.length || javaCallbacks ? ["--include-java"] : [])
              ])
      ])
    );
    if (data.jar !== jar || data.sha256 !== pin.sha256) {
      throw Error("Different callback reference");
    }
    for (const probe of data.probes) {
      // Each class implements a complete group of interfaces. Never truncate it.
      if (candidates.length + probe.ids.length > limit) {
        break;
      }
      const selected = probe.ids.map((key) => {
        const row = byId.get(key);
        if (!row || row.kind !== "method") {
          throw Error(`Unknown callback ${key}`);
        }
        if (probe.name.startsWith("JavaCallbacks")) {
          const module = data.modules[key.split("#")[0]];
          if (!module || !key.startsWith("java/")) {
            throw Error(`Unpatched callback ${key}`);
          }
          row.module = module;
        } else if (!/^(android|javax|org)\//.test(key)) {
          throw Error(`Unexpected callback owner ${key}`);
        }
        return row;
      });
      dispatch.push({ probe, selected });
      candidates.push(...selected);
    }
  }
  if ((!scopes.length || functions) && candidates.length < limit) {
    fs.mkdirSync(functionRoot);
    const data: { jar: string; modules: Record<string, string>; probe: Callback } =
      JSON.parse(
        run("python3", ["tests/coverage/android/java-types/functions.py", functionRoot])
      );
    if (data.jar !== jar) {
      throw Error("Different function reference");
    }
    if (candidates.length + data.probe.ids.length <= limit) {
      const selected = data.probe.ids.map((key) => {
        const row = byId.get(key);
        const owner = key.split("#")[0];
        const module = data.modules[owner];
        if (!row || row.kind !== "method" || !key.startsWith("java/") || !module) {
          throw Error(`Unknown function ${key}`);
        }
        row.module = module;
        return row;
      });
      functionProbe = data.probe;
      dispatch.push({ probe: functionProbe, selected });
      candidates.push(...selected);
    }
  }
  if (new Set(candidates.map((row) => row.id)).size !== candidates.length) {
    throw Error("Duplicate Android probe");
  }
  if (!candidates.length) {
    throw Error("No Android probes selected");
  }
  const frozen = freeze("java", root, directory, run, { androidSdk: true });
  // Validate the checkout through the last runtime build, before switching roots.
  frozen.verifyInputs();
  sourceRoot = frozen.sourceRoot;
  const { compiler, runner, worker, native, finish } = frozen;
  const references: string[] = [];
  const probes: {
    id: string;
    sha256: string;
    fields: string[];
    package_sources?: Record<string, string>;
    bootclasspath?: string;
    classpath?: string;
    loader_sha256?: string;
    module_enums?: string[];
    module_types?: string[];
    module_functions?: string[];
    module_callbacks?: string[];
    callbacks?: string[];
    types?: string[];
    enums?: string[];
  }[] = [];
  const benchmark = args.includes("--benchmark")
    ? args[args.indexOf("--benchmark") + 1]
    : undefined;
  const timings: Record<string, number[]> = {};
  const classes = path.join(directory, "classes");
  fs.mkdirSync(classes);
  const image = path.join(directory, "main.zx");
  if (
    classesToTest.length ||
    enumsToTest.length ||
    moduleTypes.length ||
    dispatch.length
  ) {
    run("javac", [
      "--release",
      "21",
      "-d",
      classes,
      "tests/coverage/android/SdkProbeLoader.java",
      "tests/coverage/android/java-types/JavaTypeLoader.java"
    ]);
  }
  const version = run("java", ["--version"]).trim();
  function verifySources() {
    if (JSON.stringify(inputs) !== JSON.stringify(androidInputs())) {
      throw Error("Android probe sources changed during measurement");
    }
    // Check the actual staged headers, imports and executables at each checkpoint.
    // Later edits to their checkout originals cannot affect these batches.
    return finish(references);
  }
  let batch = 0;
  function measure(selected: Row[], callback?: Callback) {
    if (!selected.length) {
      return;
    }
    // Recheck between batches, outside the timed executor loops.
    if (probes.length % 8 === 0) {
      verifySources();
    }
    const id = callback?.name ?? `AndroidBatch${batch++}`;
    // Alternate fully qualified and explicitly imported nested class access.
    const checkType = selected[0].kind === "type";
    const checkEnum = selected[0].enum_index !== undefined || !!selected[0].enum_names;
    const usesJar = checkType || checkEnum || !!callback;
    const isFunction = !!callback && callback === functionProbe;
    const moduleClasses = new Map<string, string | undefined>();
    for (const row of selected) {
      if (row.module) {
        moduleClasses.set(`${row.module}/${row.id.split("#")[0]}`, row.sdk_sha256);
      }
    }
    const moduleIds = [...moduleClasses.keys()];
    const packageAccess = !!selected[0].access_package;
    const imported = !usesJar && !packageAccess && batch % 2 === 0;
    const owners = usesJar
      ? []
      : [...new Set(selected.flatMap((row) => row.qualifiers ?? [row.owner!]))];
    const names = new Map<string, string[]>();
    for (const owner of owners) {
      const simple = owner.slice(owner.lastIndexOf(".") + 1);
      names.set(simple, [...(names.get(simple) ?? []), owner]);
    }
    const imports = imported
      ? owners.filter((owner) => {
          const simple = owner.slice(owner.lastIndexOf(".") + 1);
          return (
            simple !== "System" &&
            simple !== "String" &&
            names.get(simple)!.length === 1
          );
        })
      : [];
    // Keep the entry point outside java.*. javac must inline the constant
    // expressions in those packages because the JVM reserves their names.
    const readers = new Map<string, { name: string; checks: string[] }>();
    const assertions = callback
      ? []
      : selected.map((row, index) => {
          let test;
          let declaration = "";
          if (checkEnum) {
            test = enumAssertion(row);
          } else if (checkType) {
            // loadClass resolves the binary name without initializing an SDK stub.
            // Bootstrap types need the probe loader because their own loader is null.
            const cls = row.binary_only ? `loaded${index}` : `${row.name}.class`;
            const binary = JSON.stringify(row.id.replaceAll("/", "."));
            if (row.binary_only) {
              declaration = `Class<?> ${cls} = ${id}.class.getClassLoader().loadClass(${binary});\n`;
            }
            const loader = row.module ? `${id}.class` : cls;
            test = `${loader}.getClassLoader().loadClass(${binary}) == ${cls} && ${cls}.getName().equals(${binary}) && ${cls}.getModifiers() == ${row.modifiers} && !${cls}.isInstance(null)`;
          } else if (row.access_package) {
            const pkg = row.access_package;
            if (!readers.has(pkg)) {
              readers.set(pkg, { name: `${id}Access${readers.size}`, checks: [] });
            }
            const reader = readers.get(pkg)!;
            reader.checks.push(
              `public static final boolean check${index} = ${assertion(row, row.owner!)};`
            );
            test = `${reader.name}.check${index}`;
          } else {
            // One inventory entry may have many legal source qualifiers.
            // Verify every path and report only the original declaring field.
            test = (row.qualifiers ?? [row.owner!])
              .map((owner) =>
                assertion(
                  row,
                  imports.includes(owner)
                    ? owner.slice(owner.lastIndexOf(".") + 1)
                    : owner
                )
              )
              .join(" && ");
          }
          return `${declaration}System.out.println("${index}:" + (${test}));`;
        });
    const packageSources: Record<string, string> = {};
    const sources: string[] = [];
    for (const [pkg, { name, checks }] of readers) {
      const qualified = `${pkg}.${name}`;
      const source = `package ${pkg};\npublic class ${name} {\n${checks.join("\n")}\n}\n`;
      const file = path.join(directory, qualified.replaceAll(".", "/") + ".java");
      fs.mkdirSync(path.dirname(file), { recursive: true });
      fs.writeFileSync(file, source);
      imports.push(qualified);
      sources.push(file);
      packageSources[qualified] = createHash("sha256").update(source).digest("hex");
    }
    const source =
      callback?.source ??
      `${imports.map((owner) => `import ${owner};\n`).join("")}public class ${id} {
      public static void main(String[] args)${checkType ? " throws Exception" : ""} {
        ${assertions.join("\n")}
      }
    }\n`;
    const file = path.join(directory, `${id}.java`);
    fs.writeFileSync(file, source);
    let reference: string;
    const patched =
      checkEnum && selected[0].id.startsWith("java/")
        ? [...new Set(selected.map((row) => row.id.split("#")[0]))]
        : [];
    const isolated = !!selected[0].sdk_sha256;
    const patchRoot = checkEnum
      ? path.join(modules, isolated ? "isolated" : "regular")
      : isolated
        ? path.join(directory, "isolated-modules")
        : isFunction
          ? path.join(functionRoot, "modules")
          : callback && moduleIds.length
            ? path.join(callbackRoot, "modules")
            : moduleIds.length
              ? typeModules
              : modules;
    if (isolated) {
      // The loader checks the jar digest for each class. Also bind the exact
      // patch bytes to both the report and the timing capture through finish().
      frozen.addArtifacts(
        Object.fromEntries(
          moduleIds.map((name) => [
            `${checkEnum ? "enum" : "isolated"}/${name}.class`,
            path.join(patchRoot, `${name}.class`)
          ])
        )
      );
    }
    const patches =
      patched.length || moduleIds.length
        ? fs
            .readdirSync(patchRoot)
            .sort()
            .flatMap((name) => [
              "--patch-module",
              `${name}=${path.join(patchRoot, name)}`
            ])
        : [];
    if (moduleIds.some((id) => id.startsWith("java.base/java/security/acl/"))) {
      patches.push("--add-exports", "java.base/java.security.acl=ALL-UNNAMED");
    }
    // Keep HotSpot diagnostics for SDK classes such as StringBuffer off stdout.
    const referenceArgs = isolated
      ? [
          "-XX:+DisplayVMOutputToStderr",
          ...patches,
          "-cp",
          classes,
          "JavaTypeLoader",
          "--sha256",
          id,
          ...moduleIds.flatMap((name) => [name, moduleClasses.get(name)!])
        ]
      : moduleIds.length
        ? [...patches, "-cp", classes, "JavaTypeLoader", jar, id, ...moduleIds]
        : usesJar
          ? [...patches, "-cp", classes, "SdkProbeLoader", jar, classes, id, ...patched]
          : ["-cp", classes, id];
    const boot =
      usesJar ||
      packageAccess ||
      selected.some((row) => !row.id.startsWith("android/"));
    try {
      // A classpath entry cannot override java.base. Use the pinned SDK as
      // javac's boot class path for fields shared with the Java frontend.
      // Lambda linkage needs the JVM's LambdaMetafactory. Compile and run
      // with precisely the same SDK interfaces patched into java.base.
      const platform = isFunction
        ? patches
        : boot
          ? ["-source", "8", "-target", "8", "-bootclasspath", jar]
          : ["--release", "21", "-cp", jar];
      run("javac", [...platform, "-Xlint:none", "-d", classes, ...sources, file]);
      // Class and enum probes load android.jar. ConstantValue fields must be inlined.
      reference = run("java", referenceArgs);
    } catch (error) {
      if (callback || moduleIds.length) {
        throw error;
      }
      if (selected.length > 1) {
        const middle = Math.floor(selected.length / 2);
        measure(selected.slice(0, middle));
        measure(selected.slice(middle));
      } else {
        selected[0].detail = `Reference could not exercise this API: ${String(error).slice(0, 220)}`;
      }
      return;
    }
    references.push(reference);
    probes.push({
      id,
      sha256: createHash("sha256").update(source).digest("hex"),
      ...(packageAccess ? { package_sources: packageSources } : {}),
      ...(patched.length ? { module_enums: patched } : {}),
      ...(isFunction
        ? { module_functions: moduleIds }
        : moduleIds.length && !checkEnum
          ? callback
            ? { module_callbacks: moduleIds }
            : { module_types: moduleIds }
          : {}),
      ...(boot && !isFunction ? { bootclasspath: pin.sha256 } : {}),
      ...(usesJar
        ? {
            classpath: pin.sha256,
            loader_sha256:
              inputs[
                moduleIds.length
                  ? "java-types/JavaTypeLoader.java"
                  : "SdkProbeLoader.java"
              ],
            [callback ? "callbacks" : checkEnum ? "enums" : "types"]: selected.map(
              (row) => row.id
            )
          }
        : {}),
      fields: usesJar ? [] : selected.map((row) => row.id)
    });
    const expected = selected.map((_, index) =>
      callback ? "true\n" : `${index}:true\n`
    );
    const oracle = reference.split(/(?<=\n)/);
    const outputs: Record<string, string[]> = {};
    let compileError = "";
    let binary = "";
    try {
      run(compiler, ["source", file, "-o", image]);
      for (const [backend, execute] of Object.entries({
        zx: () => run(runner, [image]),
        portable: () => run(process.execPath, [worker, image]),
        native: () => run((binary = native(image)), [])
      })) {
        try {
          outputs[backend] = execute().split(/(?<=\n)/);
        } catch (error) {
          compileError += `${backend}: ${String(error).slice(0, 240)} `;
          outputs[backend] = [];
        }
      }
    } catch (error) {
      compileError = String(error).slice(0, 300);
    }
    selected.forEach((row, index) => {
      row.backends = {
        reference:
          oracle[index] === expected[index] && oracle.length === expected.length
            ? "pass"
            : "fail"
      };
      for (const backend of ["zx", "portable", "native"]) {
        row.backends[backend] =
          outputs[backend]?.[index] === oracle[index] &&
          outputs[backend]?.length === oracle.length
            ? "pass"
            : "fail";
      }
      row.status = Object.values(row.backends).every((status) => status === "pass")
        ? "pass"
        : "fail";
      if (row.status === "fail") {
        row.detail =
          compileError ||
          `Reference ${JSON.stringify(oracle[index])}; observed ${JSON.stringify(Object.fromEntries(Object.entries(outputs).map(([name, lines]) => [name, lines[index]])))}`;
      }
    });
    if (benchmark && selected.every((row) => row.status === "pass")) {
      const executions = Object.entries({
        reference: () => run("java", referenceArgs),
        zx: () => run(runner, [image]),
        portable: () => run(process.execPath, [worker, image]),
        native: () => run(binary, [])
      });
      for (let i = 0; i < 9; i++) {
        for (const [name, execute] of executions) {
          const start = process.hrtime.bigint();
          const output = execute();
          const elapsed = Number(process.hrtime.bigint() - start);
          if (output !== reference) {
            throw Error(`Unstable ${name} output for ${id}`);
          }
          const samples = (timings[name] ??= Array(9).fill(0));
          samples[i] += elapsed;
        }
        executions.push(executions.shift()!);
      }
    }
    console.log(
      `${id}: ${selected.filter((row) => row.status === "pass").length}/${selected.length}`
    );
  }
  // Keep class probes below the JVM method size limit. javac folds field checks.
  const fieldBatch = additional || longs || bluetooth ? 160 : 640;
  for (const [group, size] of [
    [fields.filter((row) => !row.qualifiers && !row.access_package), fieldBatch],
    [fields.filter((row) => row.access_package), fieldBatch],
    [fields.filter((row) => row.qualifiers), 80],
    [classesToTest, 320],
    [moduleTypes.filter((row) => !row.sdk_sha256), 320],
    [moduleTypes.filter((row) => row.sdk_sha256), 320],
    [enumsToTest.filter((row) => !row.id.startsWith("java/")), 144],
    [enumsToTest.filter((row) => row.id.startsWith("java/") && !row.sdk_sha256), 144],
    [enumsToTest.filter((row) => row.sdk_sha256), 144]
  ] as const) {
    for (let start = 0; start < group.length; start += size) {
      measure(group.slice(start, start + size));
    }
  }
  for (const { probe, selected } of dispatch) {
    measure(selected, probe);
  }
  verifyCalls(
    classes,
    dispatch.map(({ probe }) => probe).filter((probe) => probe !== functionProbe)
  );
  function compareBluetooth(file: string, reference: string) {
    references.push(reference);
    run(compiler, ["source", file, "-o", image]);
    for (const [backend, output] of Object.entries({
      zx: run(runner, [image]),
      portable: run(process.execPath, [worker, image]),
      native: run(native(image), [])
    })) {
      if (output !== reference) {
        throw Error(`${backend} ${path.basename(file)}: ${output}`);
      }
    }
  }
  let motoConfiguration;
  if (moto) {
    const file = path.join(root, "tests/coverage/android/BleConfiguration.java");
    const script = path.join(root, "tests/coverage/android/ble-reference.sh");
    const ids = [
      "android/bluetooth/BluetoothGattDescriptor#ENABLE_NOTIFICATION_VALUE:[B",
      "android/bluetooth/BluetoothGattDescriptor#ENABLE_INDICATION_VALUE:[B",
      "android/bluetooth/BluetoothGattDescriptor#DISABLE_NOTIFICATION_VALUE:[B",
      "android/bluetooth/BluetoothAdapter#checkBluetoothAddress(Ljava/lang/String;)Z"
    ];
    if (!ids.every((id) => rows.some((row) => row.id === id))) {
      throw Error("Missing Bluetooth configuration API in pinned SDK");
    }
    run("javac", ["--release", "8", "-cp", jar, "-d", classes, file]);
    const reference = run("sh", [script, jar, classes, directory], 720000);
    const checks = 9;
    if (reference !== "true\n".repeat(checks)) {
      throw Error(`Unexpected Moto BLE configuration: ${reference}`);
    }
    compareBluetooth(file, reference);
    // A device running API 28 cannot verify the API 37 framework implementation.
    motoConfiguration = { apiLevel: 28, checks, ids, radio: false };
    console.log(`Moto API 28: ${checks} BLE configuration checks passed`);
  }
  let heartRate;
  if (bluetooth) {
    const file = path.join(root, "tests/coverage/android/BleHeartRate.java");
    const packets = [
      "260/1024/960/1088",
      "60/1024",
      "60",
      "60",
      "255",
      "256",
      "300/65535",
      ...Array(12).fill("invalid")
    ];
    // Enumerate the valid layouts independently of the decoder's bit masks.
    const layouts = new Map<number, string>();
    function layout(flags: number, bpm: number, header: number, ...rr: number[]) {
      for (const contact of [0, 2, 6]) {
        layouts.set((flags + contact) * 10 + header, String(bpm));
        for (let n = 1; n <= rr.length; n++) {
          layouts.set(
            (flags + contact + 16) * 10 + header + n * 2,
            [bpm, ...rr.slice(0, n)].join("/")
          );
        }
      }
    }
    layout(0, 40, 2, 513, 1027, 1541, 2055);
    layout(1, 296, 3, 770, 1284, 1798);
    layout(8, 40, 4, 1027, 1541, 2055);
    layout(9, 296, 5, 1284, 1798);
    for (let i = 1; i <= 2560; i++) {
      packets.push(layouts.get(i) ?? "invalid");
    }
    const stream = [
      "0,61,start,1,992",
      "900,62,rr,2,960,1024",
      "rejected",
      "1900,61,start,1,992",
      "rejected",
      "2900,61,start,1,992",
      "suppressed",
      "12900,61,start,1,992",
      "22900,64",
      "23000,61,start,1,992",
      "rejected",
      "23200,66,resume",
      "suppressed",
      "23400,61,start,1,992"
    ];
    const battery = [
      -1,
      -1,
      ...Array.from({ length: 256 }, (_, i) => (i <= 100 ? i : -1))
    ];
    const expected = [...packets, ...stream, ...battery].join("\n") + "\n";
    run("javac", ["--release", "21", "-d", classes, file]);
    const reference = run("java", ["-cp", classes, "BleHeartRate"]);
    if (reference !== expected) {
      const lines = reference.split("\n");
      const index = expected.split("\n").findIndex((line, i) => line !== lines[i]);
      throw Error(`Unexpected JVM measurement at output line ${index + 1}`);
    }
    compareBluetooth(file, reference);
    heartRate = {
      characteristic: "0x2A37",
      cases: packets.length,
      streamSteps: stream.length,
      batteryLevel: { characteristic: "0x2A19", cases: battery.length },
      sha256: createHash("sha256").update(fs.readFileSync(file)).digest("hex")
    };
    console.log(
      `BLE Heart Rate Measurement: ${heartRate.cases} packets, ${heartRate.streamSteps} stream steps and ${battery.length} battery cases passed`
    );
  }
  if (run("sha256sum", [jar]).split(" ")[0] !== pin.sha256) {
    throw Error("Android SDK jar changed during measurement");
  }
  const measurement = {
    ...verifySources(),
    android_inputs: inputs,
    enum_sdk: enumSdk
  };
  const results = rows.map((row) => ({
    id: row.id,
    name: row.name,
    kind: row.kind,
    status: row.status ?? "untested",
    ...(row.access_package ? { access_package: row.access_package } : {}),
    ...(row.backends ? { backends: row.backends } : {}),
    ...(row.detail ? { detail: row.detail } : {})
  }));
  const verified = results.filter((row) => row.status === "pass").length;
  const failed = results.filter((row) => row.status === "fail").length;
  const report = {
    name: bluetooth ? "android-bluetooth" : "android",
    heartRate,
    motoConfiguration,
    version: `Android ${pin.android_version} · API ${pin.api_level}`,
    pin,
    total: rows.length,
    verified,
    failed,
    untested: rows.length - verified - failed,
    scope:
      "Public and same-package protected primitive and String constants (wide long values checked by decimal expansion) and selected class identity, binary name, modifiers and null instance checks. Enum probes exercise the pinned jar’s names, ordinals, values() and valueOf(String). Callback probes check dispatch through SDK interfaces and app-defined implementations. No Android device behavior is inferred.",
    executors: ["zx", "portable", "native"],
    reference: version,
    probes,
    measurement,
    results
  };
  fs.writeFileSync(path.resolve(reportPath), JSON.stringify(report) + "\n");
  console.log(
    `${verified}/${rows.length} (${((100 * verified) / rows.length).toFixed(2)}%); ${failed} failed`
  );
  if (failed) {
    process.exitCode = 1;
  } else if (benchmark) {
    if (verified !== candidates.length) {
      throw Error("Incomplete benchmark coverage");
    }
    const median_ns = Object.fromEntries(
      Object.entries(timings).map(([name, samples]) => [
        name,
        [...samples].sort((a, b) => a - b)[4]
      ])
    );
    const result = {
      pin,
      host: `${os.platform()} ${os.release()} ${os.arch()}`,
      reference: version,
      metric:
        "Sum of launch-to-exit times including stdout over all selected batches, one warmup and nine rotating rounds per batch",
      total: rows.length,
      verified,
      batches: probes.map(
        ({ id, sha256, fields, types, enums, callbacks, package_sources }) => ({
          id,
          sha256,
          ...(package_sources ? { package_sources } : {}),
          count:
            fields.length +
            (types?.length ?? 0) +
            (enums?.length ?? 0) +
            (callbacks?.length ?? 0)
        })
      ),
      capture_sha256: measurement.capture_sha256,
      frozen_imports_sha256: measurement.frozen_imports_sha256,
      android_inputs: inputs,
      enum_sdk: measurement.enum_sdk,
      artifacts: measurement.artifacts,
      samples_ns: timings,
      median_ns
    };
    fs.writeFileSync(benchmark, JSON.stringify(result, null, 2) + "\n");
    console.log(median_ns);
  }
} finally {
  fs.rmSync(directory, { recursive: true, force: true });
}
