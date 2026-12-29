import fs from "node:fs";
import path from "node:path";
import os from "node:os";
import { execFileSync } from "node:child_process";
import { remaining } from "./remaining.ts";
import { cases } from "./cases.ts";

function jar(group: string, name: string, version: string) {
  const base = path.join(
    process.env.GRADLE_USER_HOME ?? path.join(os.homedir(), ".gradle"),
    "caches/modules-2/files-2.1",
    group,
    name,
    version
  );
  const files = fs.globSync(`*/${name}-${version}.jar`, { cwd: base });
  if (files.length !== 1) {
    throw Error(`Expected one ${name}-${version}.jar under ${base}`);
  }
  return path.join(base, files[0]);
}

export function reference(dir: string, programs = [...cases, ...remaining]) {
  const stdlib = jar("org.jetbrains.kotlin", "kotlin-stdlib", "2.2.0");
  const compiler = [
    stdlib,
    ...["kotlin-compiler-embeddable", "kotlin-script-runtime", "kotlin-reflect"].map(
      (name) => jar("org.jetbrains.kotlin", name, "2.2.0")
    ),
    jar("org.jetbrains.kotlinx", "kotlinx-coroutines-core-jvm", "1.8.0"),
    jar("org.jetbrains", "annotations", "13.0")
  ].join(path.delimiter);
  const classes = path.join(dir, "classes");
  const common = path.join(dir, "Common.kt");
  const sources = programs.map(([id, rules, body, decl = ""], i) => {
    const script = id === "script";
    const input = script ? `${body}\n` : `${decl}\nfun main() {\n${body}\n}\n`;
    const file = path.join(dir, `Case${i}.${script ? "kts" : "kt"}`);
    const pkg = id === "headers" ? "clock.demo" : `sample${i}`;
    if (id === "platform") {
      fs.writeFileSync(common, `package ${pkg}\nexpect fun hour(): Int\n`);
    }
    const code =
      script || id === "headers"
        ? input
        : input.replace(
            /^(?:@file:[^\n]*\n)?/,
            (header) => `${header}package ${pkg}\n`
          );
    fs.writeFileSync(file, code);
    return { id, rules: rules.split(" "), file, input, script, pkg };
  });
  execFileSync(
    "java",
    [
      "-Xmx512m",
      "-cp",
      compiler,
      "org.jetbrains.kotlin.cli.jvm.K2JVMCompiler",
      "-no-stdlib",
      "-no-reflect",
      "-classpath",
      stdlib,
      "-d",
      classes,
      ...(fs.existsSync(common)
        ? ["-Xmulti-platform", `-Xcommon-sources=${common}`, common]
        : []),
      ...sources.filter((item) => !item.script).map((item) => item.file)
    ],
    { timeout: 120000 }
  );
  const scripting = [
    "kotlin-scripting-common",
    "kotlin-scripting-jvm",
    "kotlin-scripting-compiler-embeddable",
    "kotlin-scripting-compiler-impl-embeddable"
  ].map((name) => jar("org.jetbrains.kotlin", name, "2.2.0"));
  return sources.map(({ id, rules, input, script, file, pkg }, i) => {
    const expected = execFileSync(
      "java",
      script
        ? [
            "-Xmx512m",
            "-cp",
            [compiler, ...scripting].join(path.delimiter),
            "org.jetbrains.kotlin.cli.jvm.K2JVMCompiler",
            "-no-stdlib",
            "-no-reflect",
            "-classpath",
            [
              stdlib,
              jar("org.jetbrains.kotlin", "kotlin-script-runtime", "2.2.0"),
              ...scripting
            ].join(path.delimiter),
            "-script",
            file
          ]
        : ["-cp", [classes, stdlib].join(path.delimiter), `${pkg}.Case${i}Kt`],
      { encoding: "utf8", timeout: 60000 }
    );
    if (!expected) {
      throw Error(`No oracle output for ${id}`);
    }
    return { id, rules, input, expected, script };
  });
}

if (import.meta.main) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), "kotlin-oracle-"));
  try {
    const samples = reference(dir);
    console.log(
      samples.length,
      "JVM programs,",
      new Set(samples.flatMap((x) => x.rules)).size,
      "distinct grammar rules targeted"
    );
  } finally {
    fs.rmSync(dir, { recursive: true, force: true });
  }
}
