import type { Probes } from "../typescript/probes.ts";

export function secureBrowser(p: Probes) {
  function run(name: string, body: string) {
    p.run(name, body, undefined, "", true);
    const program = p.programs[p.programs.length - 1];
    program.browser = true;
    program.secureContext = true;
    // A null adapter is not evidence that adapter selection works.
    if (name === "GPU.requestAdapter" || name.startsWith("GPURequestAdapterOptions.")) {
      Object.assign(program, { hardwareGPU: true, expected: "false true" });
    }
    return program;
  }
  function group(
    owner: string,
    start: string,
    examples: Record<string, string>,
    end = ""
  ) {
    for (const [field, body] of Object.entries(examples)) {
      run(field ? owner + "." + field : owner, start + body + end);
    }
  }
  return { run, group };
}
