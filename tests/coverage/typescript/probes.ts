import { cases, errors } from "./cases.ts";

export type Program = {
  id: string;
  feature: string;
  source: string;
  expected?: string;
  browser?: boolean;
  hardwareGPU?: boolean;
  deviceAccess?: "midi" | "audio-capabilities";
  secureContext?: boolean;
  // Node is the reference, but a page has these APIs only at a trustworthy origin.
  securePage?: boolean;
  // Some Web APIs have different observable support in Node and secure Chromium.
  portableBrowserReference?: boolean;
  dependency?: string;
  tsx?: boolean;
  // The program writes to the console too, so its own lines begin with MARK.
  marked?: boolean;
};
// Select the same companion library when building a suite and running its batches.
export function usesWebTransport(program: Pick<Program, "feature">) {
  return program.feature.startsWith("library/WebTransport");
}

export const MARK = "#";
export type Rejection = {
  id: string;
  feature: string;
  source: string;
  diagnostic: string;
  parseError?: boolean;
  tsx?: boolean;
};
export type Contract = {
  id: string;
  feature: string;
  valid: string;
  invalid: string;
};

function fixtureName(name: string) {
  return name.replace(/\[Symbol\.(\w+)\]/g, "Symbol.$1");
}

// Fixtures come from explicit behavior tables, independently of the inventory.
// In particular a new library declaration does not automatically acquire a test.
export class Probes {
  programs: Program[] = cases.map(([id, feature, source, expected]) => ({
    id,
    feature,
    source,
    expected
  }));
  rejections: Rejection[] = errors.map(([id, feature, source, diagnostic]) => ({
    id,
    feature,
    source,
    diagnostic
  }));
  contracts: Contract[] = [];

  run(name: string, body: string, expected?: string, declarations = "", async = false) {
    this.programs.push({
      id: `run-${fixtureName(name)}`,
      feature: `library/${name}`,
      source: `${declarations}\nexport ${async ? "async " : ""}function main() {\n${body}\n}`,
      expected
    });
  }

  // Gives the programs that REGISTER adds a page with a trustworthy origin.
  onSecurePage(register: (probes: Probes) => void) {
    const first = this.programs.length;
    register(this);
    for (const program of this.programs.slice(first)) {
      program.securePage = true;
    }
  }

  // Each expression has to type-check against its intended result and fail
  // against an incompatible one. An unrecognized type or implicit any cannot
  // earn credit merely because the checker rejected (or accepted) both files.
  result(
    name: string,
    expression: string,
    type: string,
    parameters = "",
    incompatible = "null"
  ) {
    const source = (target: string) =>
      `function probe(${parameters}) {\n  const observed: ${target} = ${expression};\n  return observed;\n}\nexport function main() {}`;
    this.contracts.push({
      id: `type-${fixtureName(name)}`,
      feature: `library/${name}`,
      valid: source(type),
      invalid: source(incompatible)
    });
  }

  // Check concrete allowed and disallowed values for option bags and other
  // type-only records, including optional fields and literal unions.
  field(owner: string, member: string, value: string, invalid: string, type = owner) {
    const source = (input: string) =>
      `export function main() {\n  const option: ${type}["${member}"] = ${input};\n  print(option);\n}`;
    this.contracts.push({
      id: `field-${owner}.${member}${member === "d" ? "-value" : ""}`,
      feature: `library/${owner}.${member}`,
      valid: source(value),
      invalid: source(invalid)
    });
  }
}
