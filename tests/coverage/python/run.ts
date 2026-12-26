import { createHash } from "node:crypto";
import fs from "node:fs";
import { availableParallelism } from "node:os";
import path from "node:path";
import { Worker } from "node:worker_threads";
import { freeze, freezeWebEngine } from "../freeze.ts";
import { commands } from "./commands.ts";
import type { Result } from "./cases.ts";

// Each target needs an actual syntax node, builtin use, import or Tk export
// reference. Keep the declared targets narrow so failures remain attributable.
const verify = `import ast, builtins, json, sys
source = open(sys.argv[1], encoding='utf8').read()
lines = source.splitlines()
targets = lines[0].removeprefix('# Covers: ').split()
stdin = ''
if len(lines) > 1 and lines[1].startswith('# Stdin: '):
    stdin = json.loads(lines[1].removeprefix('# Stdin: '))
if not isinstance(stdin, str):
    raise ValueError('Stdin must be a JSON string')
nodes = list(ast.walk(ast.parse(source)))
found = {type(node).__name__ for node in nodes}
modules, aliases = set(), {}
for node in nodes:
    if isinstance(node, ast.Import):
        for item in node.names:
            modules.add(item.name.split('.')[0])
            aliases[item.asname or item.name.split('.')[0]] = item.name if item.asname else item.name.split('.')[0]
    if isinstance(node, ast.ImportFrom) and node.module:
        modules.add(node.module.split('.')[0])
        for item in node.names:
            aliases[item.asname or item.name] = node.module + '.' + item.name
for module in modules:
    found.add(('stdlib.' if module in sys.stdlib_module_names else 'package.') + module)
for node in nodes:
    if isinstance(node, ast.Constant) and (node.value is None or isinstance(node.value, bool)):
        found.add('builtin.' + str(node.value))
    if isinstance(node, ast.Name) and isinstance(node.ctx, ast.Load) and hasattr(builtins, node.id):
        found.add('builtin.' + node.id)
    if isinstance(node, (ast.Name, ast.Attribute)) and isinstance(node.ctx, ast.Load):
        parts = ast.unparse(node).split('.')
        if hasattr(builtins, parts[0]):
            found.add('builtin.' + '.'.join(parts))
        parts[0] = aliases.get(parts[0], '')
        name = '.'.join(parts)
        if name.split('.')[0] in sys.stdlib_module_names:
            found.add('stdlib.' + name)
        if name.startswith('tkinter.'):
            found.add(name.removeprefix('tkinter.') if name.startswith('tkinter.ttk.') else name)
if not targets or set(targets) - found or len(targets) != len(set(targets)):
    raise ValueError(f'Invalid coverage targets: {set(targets) - found} in {sys.argv[1]}')
receiver = None
if len(lines) > 1 and lines[1].startswith('# Calls: '):
    receiver = '@stdlib'
elif len(lines) > 1 and lines[1].startswith('# Reads: '):
    receiver = '@reads'
elif len(lines) > 1 and lines[1].startswith('# Observe: '):
    receiver = lines[1].removeprefix('# Observe: ')
    if not receiver.isidentifier() or 'tkinter' not in modules:
        raise ValueError(f'Invalid Tk receiver in {sys.argv[1]}')
print(json.dumps(dict(targets=targets, gui='tkinter' in modules, stdin=stdin, receiver=receiver)))`;

export async function python(
  root: string,
  scratch: string,
  env: NodeJS.ProcessEnv,
  only?: string[]
) {
  const directory = path.join(scratch, "python");
  fs.mkdirSync(directory, { recursive: true });
  const environment = { ...env };
  const run = commands(root, directory, environment);
  const version = run("python3", [
    "-I",
    "-c",
    "import sys; print(sys.implementation.name, sys.version)"
  ]);
  if (!version.startsWith("cpython 3.13.")) {
    throw Error(`Expected CPython 3.13, got ${version}`);
  }
  const fixtures = path.join(root, "tests/coverage/python/programs");
  const programs = fs
    .readdirSync(fixtures)
    .filter((file) => file.endsWith(".py") && (!only || only.includes(file)))
    .sort()
    .map((file) => {
      const source = path.join(directory, file);
      fs.copyFileSync(path.join(fixtures, file), source);
      const metadata = JSON.parse(run("python3", ["-I", "-c", verify, source])) as {
        targets: string[];
        gui: boolean;
        stdin: string;
        receiver: string | null;
      };
      return { source, ...metadata };
    });
  if (!programs.length) {
    throw Error(`No Python program matches ${only?.join(", ")}`);
  }
  const {
    compiler,
    runner,
    worker,
    finish,
    capture,
    sourceRoot,
    addArtifacts,
    verifyInputs
  } = freeze("python", root, directory, run);
  environment.ZIRAN_ROOT = sourceRoot;
  // The page builder needs the whole SDK, not only the frozen imports.
  const engine = programs.some(({ stdin }) => stdin)
    ? freezeWebEngine(root, directory, compiler, (command, args) =>
        run("env", [`ZIRAN_ROOT=${root}`, command, ...args])
      )
    : undefined;
  if (engine) {
    addArtifacts({
      web_worker: engine.worker,
      web_module: engine.module,
      web_wasm: engine.wasm
    });
    verifyInputs();
  }
  const inputs = programs.map(({ source }) => ({
    source,
    input: `tests/coverage/python/programs/${path.basename(source)}`
  }));
  if (programs.some(({ receiver }) => receiver)) {
    const input = "tests/coverage/python/observe.py";
    const source = path.join(directory, "observe.py");
    fs.copyFileSync(path.join(root, input), source);
    inputs.push({ source, input });
  }
  for (const { source, input } of inputs) {
    const hash = createHash("sha256").update(fs.readFileSync(source)).digest("hex");
    if (capture.inputs.find((item) => item.path === input)?.sha256 !== hash) {
      throw Error(`Program changed while freezing ${input}`);
    }
  }
  const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
  if (!Number.isSafeInteger(jobs) || jobs < 1 || jobs > availableParallelism()) {
    throw Error("ZIRAN_COVERAGE_JOBS must be between 1 and the number of processors");
  }
  const count = Math.min(jobs, programs.length);
  const finished: { expected: string; results: Result[] }[] = new Array(
    programs.length
  );
  let completed = 0;
  const workers: Worker[] = [];
  const runs = Array.from(
    { length: count },
    (_, index) =>
      new Promise<void>((resolve, reject) => {
        const task = new Worker(new URL("./cases.ts", import.meta.url), {
          workerData: {
            root,
            environment,
            scratch: directory,
            directory: path.join(directory, `cases-${index}`),
            compiler,
            runner,
            worker,
            engine,
            programs: programs.filter((_, i) => i % count === index)
          }
        });
        workers.push(task);
        let next = index;
        task.on("message", (result: { expected: string; results: Result[] }) => {
          const name = path.basename(programs[next].source);
          finished[next] = result;
          next += count;
          // Report each program at once, so a run that is stopped keeps its results.
          const failed = result.results.find((item) => item.status === "fail");
          process.stderr.write(
            `Python ${++completed}/${programs.length} ${name}: ${failed ? `FAIL ${failed.detail}` : "pass"}\n`
          );
        });
        task.once("error", reject);
        task.once("exit", (code) => {
          if (code !== 0 || next < programs.length) {
            reject(Error(`Python worker ${index} exited early (${code})`));
          } else {
            resolve();
          }
        });
      })
  );
  try {
    await Promise.all(runs);
  } finally {
    await Promise.all(workers.map((task) => task.terminate()));
  }
  const results = finished.flatMap((item) => item.results);
  const reference = [version, ...finished.map((item) => item.expected)];
  return Object.assign(results, { measurement: finish(reference) });
}
