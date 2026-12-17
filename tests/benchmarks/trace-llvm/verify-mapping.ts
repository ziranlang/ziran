import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { fileURLToPath } from "node:url";
import { freeze } from "../../coverage/freeze.ts";

const root = fileURLToPath(new URL("../../../", import.meta.url));
const scratch = fileURLToPath(new URL(".", import.meta.url));
const directory = process.argv[2] && path.resolve(process.argv[2]);
if (!directory || fs.existsSync(directory)) {
  throw Error("Pass a fresh output directory");
}
fs.mkdirSync(directory, { recursive: true });
for (const key of Object.keys(process.env)) {
  if (key.startsWith("ZIRAN_")) {
    delete process.env[key];
  }
}
let number = 0;

function run(
  command: string,
  args: string[],
  extra: Record<string, string> = {}
): string {
  const id = String(++number).padStart(4, "0");
  fs.writeFileSync(
    path.join(directory, id + ".command.json"),
    JSON.stringify([command, ...args])
  );
  fs.writeFileSync(
    path.join(directory, id + ".env.json"),
    JSON.stringify(
      Object.fromEntries(
        Object.entries({ ...process.env, ...extra }).filter(([key]) =>
          key.startsWith("ZIRAN_")
        )
      )
    )
  );
  const result = spawnSync(command, args, {
    cwd: root,
    encoding: "utf8",
    env: { ...process.env, ...extra },
    timeout: 120000,
    maxBuffer: 16 * 1024 * 1024
  });
  fs.writeFileSync(path.join(directory, id + ".stdout"), result.stdout ?? "");
  fs.writeFileSync(path.join(directory, id + ".stderr"), result.stderr ?? "");
  fs.writeFileSync(
    path.join(directory, id + ".status.json"),
    JSON.stringify({
      status: result.status,
      signal: result.signal,
      error: result.error?.message
    })
  );
  if (result.error || result.status !== 0) {
    throw Error(`${id}: ${command} failed`);
  }
  if (
    extra.ZIRAN_ZX01_JIT === "profile" &&
    !/ZX01 LLVM JIT attempts=\d+ compiled=\d+ bytes=\d+ compile_ns=\d+ entries=\d+ iterations=\d+/.test(
      result.stderr
    )
  ) {
    throw Error(`${id}: missing actual LLVM JIT profile`);
  }
  return result.stdout;
}

const digest = (file: string) =>
  createHash("sha256").update(fs.readFileSync(file)).digest("hex");
const testFiles = [
  fileURLToPath(import.meta.url),
  ...[
    "dictionary-policy.ts",
    "dictionary-prototypes.js",
    "dictionary-semantics.py"
  ].map((name) => path.join(scratch, name))
];
const testHashes = Object.fromEntries(testFiles.map((file) => [file, digest(file)]));
const captured = freeze("python", root, directory, run);
process.env.ZIRAN_ROOT = captured.sourceRoot;
run("make", ["-s", "-j1", "build/libzxguest.so"]);
fs.copyFileSync(
  path.join(root, "build/libzxguest.so"),
  path.join(directory, "libzxguest.so")
);
captured.addArtifacts({ llvm_loop_provider: path.join(directory, "libzxguest.so") });
console.log("SOURCE_CAPTURE_COMPLETE", directory);
const results: any[] = [];
const failures: any[] = [];

function check(name: string, source: string, extension: string, expected?: string) {
  const input = path.join(directory, name + extension);
  fs.writeFileSync(
    input,
    source
      .replaceAll(root + "/modules/", captured.sourceRoot + "/modules/")
      .replaceAll("../../../modules/", captured.sourceRoot + "/modules/")
  );
  const image = path.join(directory, name + ".zx");
  let reference: string;
  try {
    run(captured.compiler, ["source", input, "-o", image]);
    reference = extension === ".py" ? run("python3", [input]) : expected!;
  } catch (error) {
    failures.push({ name, provider: "compile/reference", error: String(error) });
    return;
  }
  const stdout: Record<string, string> = {};
  const providers: Record<string, () => string> = {
    zx_off: () => run(captured.runner, [image], { ZIRAN_ZX01_JIT: "0" }),
    zx_profile: () =>
      run(captured.runner, [image], {
        ZIRAN_ZX01_JIT: "profile",
        ZIRAN_ZX01_LLVM: path.join(directory, "libzxguest.so")
      }),
    portable: () => run(process.execPath, [captured.worker, image]),
    native: () => run(captured.native(image), [])
  };
  for (const [provider, execute] of Object.entries(providers)) {
    try {
      stdout[provider] = execute();
      if (stdout[provider] !== reference) {
        throw Error("stdout mismatch");
      }
      console.log("PASS", name, provider);
    } catch (error) {
      failures.push({ name, provider, error: String(error) });
      console.log("FAIL", name, provider, String(error));
    }
  }
  results.push({
    name,
    source_sha256: digest(input),
    image_sha256: digest(image),
    stdout
  });
}

check(
  "mapping-minimal",
  `import { print } from "ziran";
import { primitiveHash, primitiveEqual } from "${root}/modules/python/dictionary.c";
const hash = primitiveHash((x:any)=>23), equal = primitiveEqual((a:any,b:any)=>a===b);
print(hash(7), hash(""), hash("a"), equal("a","a"), equal("a","b"));
`,
  ".ts",
  "23 0 3826002220 true false\n"
);
{
  check(
    "dictionary-policy",
    fs.readFileSync(path.join(scratch, "dictionary-policy.ts"), "utf8"),
    ".ts",
    "dictionary-policy PASS\n"
  );
  const prototypes = fs.readFileSync(
    path.join(scratch, "dictionary-prototypes.js"),
    "utf8"
  );
  const plain = prototypes
    .split("\n")
    .filter(
      (line) =>
        !line.startsWith("import { primitiveHash }") &&
        !line.includes("pristine primitive policy active")
    )
    .join("\n")
    .replace(
      'import { print } from "ziran";',
      "const print = (...args) => console.log(...args);"
    )
    .replace("const hash = primitiveHash(stringHash);", "const hash = stringHash;");
  const reference = path.join(directory, "dictionary-prototypes-reference.mjs");
  fs.writeFileSync(reference, plain);
  check("dictionary-prototypes", prototypes, ".js", run(process.execPath, [reference]));
  check(
    "dictionary-semantics",
    fs.readFileSync(path.join(scratch, "dictionary-semantics.py"), "utf8"),
    ".py"
  );
}
for (const file of testFiles) {
  if (digest(file) !== testHashes[file]) {
    throw Error(`Test source changed: ${file}`);
  }
}
const proof = captured.finish(results.map((result) => Object.values(result.stdout)));
fs.writeFileSync(
  path.join(directory, "result.json"),
  JSON.stringify({ results, failures, testHashes, proof }, null, 2)
);
if (failures.length) {
  throw Error(`CHECKPOINT_FAILED ${failures.length}`);
}
console.log("CHECKPOINT_PASS", results.length);
