import { API, DiagnosticCategory } from "typescript-reference/unstable/sync";
import fs from "node:fs";
import path from "node:path";
import { execFileSync, spawnSync } from "node:child_process";

// Use one configured project with exactly one source at a time. A new snapshot
// replaces the previous script, so declarations never leak between fixtures.
export function conformance(
  directory: string,
  compiler: string,
  archive: string,
  ids: Set<string>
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
    cases: { id: string; source: string }[];
    excluded: number;
  } = JSON.parse(fs.readFileSync(data, "utf8"));
  const selected = new Set(profile.cases.map((test) => test.id));
  if (
    profile.archive !== archive ||
    selected.size !== profile.cases.length ||
    selected.size + profile.excluded !== ids.size ||
    [...selected].some((id) => !ids.has(id))
  ) {
    throw Error("TypeScript conformance inventory drift");
  }
  const file = path.join(cwd, "case.ts");
  const config = path.join(cwd, "tsconfig.json");
  fs.writeFileSync(
    config,
    JSON.stringify({
      compilerOptions: {
        target: "ESNext",
        module: "ESNext",
        moduleResolution: "bundler",
        noEmit: true,
        strict: true,
        types: [],
        lib: ["ESNext"],
        skipLibCheck: true
      },
      files: ["case.ts"]
    })
  );
  const api = new API({ cwd });
  let opened = false;
  function reference(source: string) {
    fs.writeFileSync(file, source);
    const snapshot = api.updateSnapshot(
      opened ? { fileChanges: { changed: [file] } } : { openProjects: [config] }
    );
    opened = true;
    try {
      const project = snapshot.getProject(config);
      if (!project || project.rootFiles.length !== 1 || project.rootFiles[0] !== file) {
        throw Error("Invalid TypeScript conformance project");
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
      const parse = program.getSyntacticDiagnostics(file);
      const diagnostics = parse.length ? parse : program.getSemanticDiagnostics(file);
      const first = diagnostics.find((d) => d.category === DiagnosticCategory.Error);
      return first ? `TS${first.code}` : "accept";
    } finally {
      snapshot.dispose();
    }
  }
  try {
    if (
      reference('let v: number = "wrong";') !== "TS2322" ||
      reference("let v: number = 1;") !== "accept" ||
      reference("let v = ;") !== "TS1109"
    ) {
      throw Error("TypeScript reference controls failed");
    }
    return profile.cases.map(({ id, source }) => {
      const expected = reference(source);
      const result = spawnSync(compiler, ["check", file], {
        cwd,
        encoding: "utf8",
        timeout: 10000,
        env: {
          ...process.env,
          ZIRAN_ROOT: path.resolve(import.meta.dirname, "../../..")
        }
      });
      if (
        result.error &&
        (result.error as NodeJS.ErrnoException).code !== "ETIMEDOUT"
      ) {
        throw result.error;
      }
      const output = (result.stderr || result.stdout || "")
        .replaceAll(cwd + path.sep, "")
        .trim();
      const observed =
        result.signal ??
        (result.status === 0
          ? "accept"
          : (/\b(TS\d+):/.exec(output)?.[1] ?? "unclassified rejection"));
      const pass = observed === expected;
      const state = expected === "accept" ? "pass" : "reject";
      return {
        id: `conformance/${id.slice("tests/cases/conformance/".length)}`,
        feature: id,
        status: pass ? ("pass" as const) : ("fail" as const),
        expected,
        observed,
        backends: { reference: state, ziran: pass ? state : "fail" },
        ...(!pass
          ? {
              detail: `Expected ${expected}, observed ${observed}. ${output.slice(0, 500)}`
            }
          : {})
      };
    });
  } finally {
    api.close();
  }
}
