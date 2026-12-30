import type { Probes } from "../typescript/probes.ts";

// Each emitted program runs in its own Chromium document and ZX host.
export function browserProbes(p: Probes) {
  function run(name: string, body: string, async = false) {
    p.run(name, body, undefined, "", async);
    p.programs[p.programs.length - 1].browser = true;
  }
  function marked(name: string, body: string) {
    run(name, body);
    p.programs[p.programs.length - 1].marked = true;
  }
  function group(name: string, setup: string, cases: Record<string, string>) {
    for (const [member, body] of Object.entries(cases)) {
      run(`${name}.${member}`, setup + body);
    }
  }
  return { run, group, marked };
}
