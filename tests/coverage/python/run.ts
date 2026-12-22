import { createHash } from "node:crypto";
import { spawnSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { freeze } from "../freeze.ts";
import { decode } from "../../../src/zx/format.ts";
import { useCExecutor, webBindings } from "../../../src/platform/web/execution.ts";

type Result = {
  id: string;
  feature: string;
  status: "pass" | "fail";
  backends: Record<string, string>;
  detail?: string;
};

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
print(json.dumps(dict(targets=targets, gui='tkinter' in modules, stdin=stdin)))`;

export function python(root: string, scratch: string, env: NodeJS.ProcessEnv) {
  const directory = path.join(scratch, "python");
  fs.mkdirSync(directory, { recursive: true });
  const environment = { ...env };
  function run(command: string, args: string[], input?: string) {
    const result = spawnSync(command, args, {
      env: environment,
      // Programs may create files. Keep reference I/O in the suite scratch space.
      cwd: input === undefined ? root : fs.mkdtempSync(path.join(directory, "run-")),
      input,
      encoding: "utf8",
      // A small import can pull a whole library into the native translation
      // unit. Allow time for optimization without extending program execution.
      timeout:
        command === (process.env.CC ?? "cc") &&
        args.includes(path.join(directory, "program.c"))
          ? 1800000
          : 120000
    });
    if (result.error) {
      throw result.error;
    }
    if (result.status !== 0) {
      throw Error(
        result.stderr ||
          `${path.basename(command)} exited with ${result.signal ?? result.status}`
      );
    }
    return result.stdout;
  }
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
    .filter((file) => file.endsWith(".py"))
    .sort()
    .map((file) => {
      const source = path.join(directory, file);
      fs.copyFileSync(path.join(fixtures, file), source);
      const metadata = JSON.parse(run("python3", ["-I", "-c", verify, source])) as {
        targets: string[];
        gui: boolean;
        stdin: string;
      };
      return { source, ...metadata };
    });
  const { compiler, runner, worker, native, finish, capture, sourceRoot } = freeze(
    "python",
    root,
    directory,
    run
  );
  environment.ZIRAN_ROOT = sourceRoot;
  for (const { source } of programs) {
    const input = `tests/coverage/python/programs/${path.basename(source)}`;
    const hash = createHash("sha256").update(fs.readFileSync(source)).digest("hex");
    if (capture.inputs.find((item) => item.path === input)?.sha256 !== hash) {
      throw Error(`Program changed while freezing ${input}`);
    }
  }
  const results: Result[] = [];
  const reference = [version];
  const image = path.join(directory, "program.zx");
  // Build the image as a web page and run it in Chromium. The driver fails when
  // the console differs from the expected output.
  function runPage(expected: string) {
    const page = path.join(directory, "page");
    fs.rmSync(page, { recursive: true, force: true });
    fs.mkdirSync(page);
    const output = path.join(page, "index");
    // The page builder needs the whole SDK, not only the frozen imports.
    run("env", [
      `ZIRAN_ROOT=${root}`,
      compiler,
      "build",
      image,
      "--target",
      "web",
      "-o",
      output
    ]);
    if (!fs.existsSync(`${output}.wasm`)) {
      throw Error("The web build did not select the Wasm C executor");
    }
    fs.copyFileSync(`${output}.html`, path.join(page, "client.html"));
    fs.writeFileSync(path.join(directory, "page.txt"), expected);
    const driver = path.join(root, "tests/zx-image/web_browser.mjs");
    run(process.execPath, [driver, directory, "page"]);
    return expected;
  }
  for (const { source, targets, gui, stdin } of programs) {
    const executeProgram = (command: string, args: string[]) =>
      gui
        ? run("xvfb-run", ["-a", command, ...args], stdin)
        : run(command, args, stdin);
    const expected = executeProgram("python3", ["-I", source]);
    if (!expected) {
      throw Error(`No reference output for ${source}`);
    }
    reference.push(expected);
    const backends: Record<string, string> = {};
    const errors: string[] = [];
    const stages = function* (): Generator<[string, () => string]> {
      yield ["compile", () => run(compiler, ["source", source, "-o", image])];
      yield ["zx", () => executeProgram(runner, [image])];
      if (!gui) {
        // Use the engine that a web build picks for this image. The suite cannot
        // feed standard input to a page, so those programs stay in Node.
        const program = decode(fs.readFileSync(image));
        yield !stdin && useCExecutor(program, webBindings(program))
          ? ["browser", () => runPage(expected)]
          : ["portable", () => executeProgram(process.execPath, [worker, image])];
      }
      yield ["native", () => executeProgram(native(image), [])];
    };
    for (const [name, execute] of stages()) {
      try {
        const output = execute();
        if (name !== "compile" && output !== expected) {
          throw Error(
            `Expected ${JSON.stringify(expected)}, got ${JSON.stringify(output)}`
          );
        }
        backends[name] = "pass";
      } catch (error) {
        if (error instanceof Error && "code" in error) {
          throw error;
        }
        backends[name] = "fail";
        errors.push(
          `${name} ${String(error)
            .replaceAll(directory + "/", "")
            .replaceAll(root + "/", "")
            .slice(0, 360)}`
        );
        if (name === "compile") {
          break;
        }
      }
    }
    for (const feature of targets) {
      results.push({
        id: `${path.basename(source)}-${feature}`,
        feature,
        status: errors.length ? "fail" : "pass",
        backends,
        ...(errors.length ? { detail: errors.join("\n") } : {})
      });
    }
  }
  return Object.assign(results, { measurement: finish(reference) });
}
