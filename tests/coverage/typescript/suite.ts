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

export function suite() {
  const probes = new Probes();
  syntax(probes);
  dom(probes);
  web(probes);
  documentCases(probes);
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
