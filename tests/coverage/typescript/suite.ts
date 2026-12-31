import { registerLibrary } from "../javascript/registrations.ts";
import { attributeValues } from "./attributes.ts";
import { eventValues } from "./events.ts";
import { reflectionCases } from "./reflection.ts";
import { elementCases } from "./elements.ts";
import { documentCases } from "./document.ts";
import { web } from "./web.ts";
import { intrinsics } from "./intrinsics.ts";
import { symbols } from "./symbols.ts";
import { dom } from "./dom.ts";
import { promises, errorsAndDisposal } from "./async.ts";
import { objects, functions, decorators } from "./objects.ts";
import { collections, iterators } from "./collections.ts";
import { primitives, dates, regexps } from "./primitives.ts";
import { intl } from "./intl.ts";
import { temporal } from "./temporal.ts";
import { arrays, buffers } from "./arrays.ts";
import { Probes } from "./probes.ts";
import { syntax } from "./syntax.ts";

export function baseProbes() {
  const probes = new Probes();
  syntax(probes);
  dom(probes);
  web(probes);
  documentCases(probes);
  elementCases(probes);
  attributeValues(probes);
  reflectionCases(probes);
  eventValues(probes);
  symbols(probes);
  intrinsics(probes);
  promises(probes);
  errorsAndDisposal(probes);
  objects(probes);
  functions(probes);
  decorators(probes);
  collections(probes);
  iterators(probes);
  primitives(probes);
  dates(probes);
  regexps(probes);
  intl(probes);
  temporal(probes);
  arrays(probes);
  buffers(probes);
  return probes;
}

export function suite(only?: string[]) {
  const probes = baseProbes();
  // Prefer the original TypeScript case for an ID shared by both frontends.
  // Keep collisions for different features visible to the oracle's ID check.
  const original = new Map(probes.programs.map(({ id, feature }) => [id, feature]));
  const boundary = probes.programs.length;
  registerLibrary(probes);
  probes.programs = probes.programs.filter(
    ({ id, feature }, index) => index < boundary || original.get(id) !== feature
  );
  // Report IDs for upstream files are checked against the pinned archive,
  // independently of the executable and declaration probes.
  const upstream = only?.filter((id) => id.startsWith("conformance/"));
  if (only && upstream) {
    const ids = new Set(only);
    for (const id of upstream) {
      ids.delete(id);
    }
    const selected = ({ id }: { id: string }) => ids.has(id);
    probes.programs = probes.programs.filter(selected);
    probes.contracts = probes.contracts.filter(selected);
    probes.rejections = probes.rejections.filter(selected);
    for (const { id } of [
      ...probes.programs,
      ...probes.contracts,
      ...probes.rejections
    ]) {
      ids.delete(id);
    }
    if (ids.size || !only.length) {
      throw Error(`Unknown TypeScript fixture: ${[...ids].join(", ")}`);
    }
  }
  return Object.assign(probes, { upstream });
}
