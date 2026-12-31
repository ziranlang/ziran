import { API, DiagnosticCategory } from "typescript-reference/unstable/sync";
import fs from "node:fs";
import path from "node:path";
import { execFileSync, spawnSync } from "node:child_process";

type Script = { id: string; source: string };
type Fixture = { id: string; files: Record<string, string> };

function reportId(id: string) {
  return `conformance/${id.slice("tests/cases/conformance/".length)}`;
}

export function selectFixtures(cases: Script[], projects: Fixture[], only?: string[]) {
  if (!only) {
    return { cases, projects };
  }
  const remaining = new Set(only);
  // A complete diagnostic run exceeds the system argument limit if every
  // project is named separately. Match only explicit directory boundaries.
  const directories = only.filter((id) => id.endsWith("/"));
  const take = ({ id }: Script | Fixture) => {
    const name = reportId(id);
    let selected = remaining.delete(name);
    for (const directory of directories) {
      if (name.startsWith(directory)) {
        remaining.delete(directory);
        selected = true;
      }
    }
    return selected;
  };
  const result = { cases: cases.filter(take), projects: projects.filter(take) };
  if (remaining.size || !only.length) {
    throw Error(`Unknown TypeScript conformance fixture: ${[...remaining].join(", ")}`);
  }
  return result;
}

export function conformance(
  directory: string,
  compiler: string,
  archive: string,
  ids: Set<string>,
  sourceRoot: string,
  only?: string[]
) {
  const cwd = path.join(directory, "conformance");
  fs.mkdirSync(cwd);
  const data = path.join(cwd, "cases.json");
  execFileSync("python3", [
    "-B",
    path.join(import.meta.dirname, "conformance.py"),
    data
  ]);
  const profile: {
    archive: string;
    cases: Script[];
    projects: Fixture[];
    excluded: number;
  } = JSON.parse(fs.readFileSync(data, "utf8"));
  const tests = [...profile.cases, ...profile.projects];
  const selected = new Set(tests.map((test) => test.id));
  if (
    profile.archive !== archive ||
    selected.size !== tests.length ||
    selected.size + profile.excluded !== ids.size ||
    [...selected].some((id) => !ids.has(id))
  ) {
    throw Error("TypeScript conformance inventory drift");
  }
  // Validate the entire archive first. Filtering must not hide inventory drift.
  const { cases, projects } = selectFixtures(profile.cases, profile.projects, only);
  return compareFixtures(cwd, compiler, cases, projects, sourceRoot);
}

export function compareFixtures(
  cwd: string,
  compiler: string,
  cases: Script[],
  projects: Fixture[],
  sourceRoot = path.resolve(import.meta.dirname, "../../..")
) {
  const options = {
    target: "ESNext",
    module: "ESNext",
    moduleResolution: "bundler",
    noEmit: true,
    strict: true,
    types: [],
    lib: ["ESNext"]
  };
  const api = new API({ cwd });
  let previous: string | undefined;
  function reference(config: string, files: string[]) {
    // Reuse the standalone project. Switch projects atomically for fixtures
    // with their own file names so module resolution cannot reuse stale files.
    const snapshot = api.updateSnapshot(
      previous === config
        ? { fileChanges: { changed: files } }
        : { openProjects: [config], closeProjects: previous ? [previous] : [] }
    );
    previous = config;
    try {
      const project = snapshot.getProject(config);
      const roots = new Set(project?.rootFiles);
      if (
        !project ||
        roots.size !== files.length ||
        files.some((file) => !roots.has(file))
      ) {
        throw Error(`Invalid TypeScript conformance roots: ${config}`);
      }
      const program = project.program;
      const errors = [
        ...program.getConfigFileParsingDiagnostics(),
        ...program.getProgramDiagnostics(),
        ...program.getGlobalDiagnostics()
      ].filter((d) => d.category === DiagnosticCategory.Error);
      if (errors.length) {
        throw Error(`Invalid TypeScript checker configuration: ${errors[0].text}`);
      }
      return files.map((file) => {
        const parse = program.getSyntacticDiagnostics(file);
        const diagnostics = parse.length ? parse : program.getSemanticDiagnostics(file);
        const first = diagnostics.find((d) => d.category === DiagnosticCategory.Error);
        return first ? `TS${first.code}` : "accept";
      });
    } finally {
      snapshot.dispose();
    }
  }
  function check(directory: string, file: string) {
    const result = spawnSync(compiler, ["check", file], {
      cwd: directory,
      encoding: "utf8",
      timeout: 10000,
      env: {
        ...process.env,
        ZIRAN_ROOT: sourceRoot
      }
    });
    if (result.error && (result.error as NodeJS.ErrnoException).code !== "ETIMEDOUT") {
      throw result.error;
    }
    const output = (result.stderr || result.stdout || "")
      .replaceAll(directory + path.sep, "")
      .trim();
    // A diagnostic from an imported file cannot satisfy a root's own error.
    const diagnostic = /^(.+?):\d+:\d+: (TS\d+):/.exec(output);
    const observed =
      result.signal ??
      (result.status === 0
        ? "accept"
        : !diagnostic
          ? "unclassified rejection"
          : diagnostic[1] === path.relative(directory, file)
            ? diagnostic[2]
            : `${diagnostic[1]} ${diagnostic[2]}`);
    return { observed, output };
  }
  function compare(id: string, directory: string, files: string[], codes: string[]) {
    const checks = files.map((file) => check(directory, file));
    const mismatch = checks.findIndex((result, i) => result.observed !== codes[i]);
    const pass = mismatch === -1;
    const state = codes.every((code) => code === "accept") ? "pass" : "reject";
    const summary = (values: string[]) =>
      files.length === 1
        ? values[0]
        : files
            .map((file, i) => `${path.relative(directory, file)}: ${values[i]}`)
            .join(", ");
    return {
      id: reportId(id),
      feature: id,
      status: pass ? ("pass" as const) : ("fail" as const),
      expected: summary(codes),
      observed: summary(checks.map((result) => result.observed)),
      backends: { reference: state, ziran: pass ? state : "fail" },
      ...(!pass
        ? {
            detail: `${path.relative(directory, files[mismatch])}: expected ${codes[mismatch]}, observed ${checks[mismatch].observed}. ${checks[mismatch].output.slice(0, 500)}`
          }
        : {})
    };
  }
  const file = path.join(cwd, "case.ts");
  const config = path.join(cwd, "tsconfig.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      compilerOptions: { ...options, skipLibCheck: true },
      files: ["case.ts"]
    })
  );
  function standalone(source: string) {
    fs.writeFileSync(file, source);
    return reference(config, [file])[0];
  }
  try {
    if (
      standalone('let v: number = "wrong";') !== "TS2322" ||
      standalone("let v: number = 1;") !== "accept" ||
      standalone("let v = ;") !== "TS1109"
    ) {
      throw Error("TypeScript reference controls failed");
    }
    const results = cases.map(({ id, source }) =>
      compare(id, cwd, [file], [standalone(source)])
    );
    for (const { id, files } of projects) {
      const directory = fs.mkdtempSync(path.join(cwd, "project-"));
      try {
        const roots = Object.entries(files).map(([name, source]) => {
          const root = path.join(directory, name);
          fs.mkdirSync(path.dirname(root), { recursive: true });
          fs.writeFileSync(root, source);
          return root;
        });
        const project = path.join(directory, "tsconfig.json");
        fs.writeFileSync(
          project,
          JSON.stringify({
            compilerOptions: {
              ...options,
              allowJs: true,
              checkJs: true,
              jsx: "preserve",
              skipLibCheck: false
            },
            files: Object.keys(files)
          })
        );
        results.push(compare(id, directory, roots, reference(project, roots)));
      } catch (error) {
        throw Error(`Cannot compare ${id}`, { cause: error });
      } finally {
        fs.rmSync(directory, { recursive: true });
      }
    }
    return results;
  } finally {
    api.close();
  }
}
