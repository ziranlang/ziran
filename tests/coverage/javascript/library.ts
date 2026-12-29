// The declarations and behavior fixtures are shared. Compile and execute the
// reference emitter's JavaScript independently of every TypeScript result.
import fs from "node:fs";
import path from "node:path";
import { spawnSync } from "node:child_process";
import { builtins } from "./builtins.ts";
import { customElementsProbes } from "./custom-elements.ts";
import { domLists } from "./dom-lists.ts";
import { windowTasks } from "./window-tasks.ts";
import { documentStreams } from "./document-streams.ts";
import { documents } from "./document.ts";
import { attributes, extraReflection } from "./attributes.ts";
import { requests } from "./requests.ts";
import { xmlHttpRequests } from "./xml-http-request.ts";
import { canvas, canvasTransfers } from "./canvas.ts";
import { fileReaders } from "./file-reader.ts";
import { messaging } from "./messaging.ts";
import { offlineAudio } from "./offline-audio.ts";
import { tables } from "./tables.ts";
import { images } from "./images.ts";
import { displayGlobals } from "./display-globals.ts";
import { pageMemory, wasmExceptions, wasmValues } from "./page-memory.ts";
import { pageGlobals } from "./page-globals.ts";
import { globalHandlers } from "./global-handlers.ts";
import { animations } from "./animations.ts";
import { fonts } from "./fonts.ts";
import { webgl, webglDrawing } from "./webgl.ts";
import { typedStyle } from "./typed-style.ts";
import { browserValues } from "./browser-values.ts";
import { geometry } from "./geometry.ts";
import { svg } from "./svg-values.ts";
import { svgFilters } from "./svg-filters.ts";
import { stylesheet } from "./stylesheet.ts";
import { selections } from "./selection.ts";
import { formRanges, forms } from "./forms.ts";
import { trees } from "./trees.ts";
import { xml, xpath, xpathEvaluators, xpathNodes } from "./xml.ts";
import { listeners, pageListeners } from "./listeners.ts";
import { events } from "./events.ts";
import { inputEvents } from "./input-events.ts";
import { eventConstructors, pageEvents } from "./page-events.ts";
import { cssom } from "./cssom.ts";
import { media } from "./media.ts";
import { navigatorProbes, viewport } from "./viewport.ts";
import { transfer } from "./transfer.ts";
import { frameState, realms } from "./realms.ts";
import { rtcErrors, rtcValues } from "./rtc.ts";
import {
  navigationTimingProbes,
  performanceObservers,
  performanceProbes
} from "./performance.ts";
import { oracle } from "../typescript/oracle.ts";
import { suite } from "../typescript/suite.ts";
import { runPrograms } from "../typescript/programs.ts";

export function libraryProbes(limit: number, selected?: Set<string>) {
  const probes = suite();
  const sharedCount = probes.programs.length;
  builtins(probes);
  documents(probes);
  attributes(probes);
  selections(probes);
  forms(probes);
  trees(probes);
  xml(probes);
  listeners(probes);
  events(probes);
  cssom(probes);
  media(probes);
  viewport(probes);
  transfer(probes);
  xpath(probes);
  performanceProbes(probes);
  realms(probes);
  canvas(probes);
  webgl(probes);
  stylesheet(probes);
  browserValues(probes);
  geometry(probes);
  svg(probes);
  svgFilters(probes);
  typedStyle(probes);
  inputEvents(probes);
  pageEvents(probes);
  globalHandlers(probes);
  pageGlobals(probes);
  pageMemory(probes);
  images(probes);
  displayGlobals(probes);
  tables(probes);
  offlineAudio(probes);
  messaging(probes);
  documentStreams(probes);
  windowTasks(probes);
  customElementsProbes(probes);
  domLists(probes);
  xpathNodes(probes);
  xpathEvaluators(probes);
  formRanges(probes);
  extraReflection(probes);
  wasmValues(probes);
  eventConstructors(probes);
  wasmExceptions(probes);
  fileReaders(probes);
  performanceObservers(probes);
  rtcValues(probes);
  rtcErrors(probes);
  frameState(probes);
  pageListeners(probes);
  canvasTransfers(probes);
  requests(probes);
  xmlHttpRequests(probes);
  navigatorProbes(probes);
  navigationTimingProbes(probes);
  webglDrawing(probes);
  animations(probes);
  fonts(probes);
  probes.contracts = [];
  probes.rejections = [];
  // Keep the established JavaScript case when the shared suite adds the same
  // ID for the same API. Distinct cases and conflicts within a suite stay visible.
  const local = new Map(
    probes.programs.slice(sharedCount).map(({ id, feature }) => [id, feature])
  );
  probes.programs = probes.programs.filter(
    ({ id, feature }, index) =>
      feature.startsWith("library/") &&
      (index >= sharedCount || local.get(id) !== feature)
  );
  if (selected) {
    probes.programs = probes.programs.filter(({ id }) => selected.has(`api/${id}`));
  } else {
    probes.programs = probes.programs.slice(0, limit);
  }
  return probes;
}

export function prepareLibrary(
  directory: string,
  env: NodeJS.ProcessEnv,
  referenceNode: string,
  version: string,
  probes: ReturnType<typeof libraryProbes>
) {
  const installed = JSON.parse(
    fs.readFileSync(
      new URL(import.meta.resolve("typescript-reference/package.json")),
      "utf8"
    )
  );
  if (version !== installed.version) {
    throw Error(`JavaScript library fixtures require TypeScript ${version}`);
  }
  const expected = oracle(
    directory,
    probes,
    (file, args, cwd) => {
      const result = spawnSync(file, args, {
        cwd,
        env,
        encoding: "utf8",
        timeout: 180000,
        maxBuffer: 4 * 1024 * 1024
      });
      if (result.error) {
        throw result.error;
      }
      if (result.signal) {
        throw Error(`Reference exited on ${result.signal}`);
      }
      return { ok: result.status === 0, stdout: result.stdout, stderr: result.stderr };
    },
    referenceNode
  );
  const sources = path.join(directory, "oracle");
  // Hash both the independently generated modules and their actual observations.
  const evidence = () =>
    JSON.stringify(
      probes.programs.map(({ id, feature, browser }) => [
        id,
        feature,
        browser ? "chromium" : "node",
        fs.readFileSync(path.join(sources, id + ".js"), "utf8"),
        expected[id]
      ])
    );
  return { sources, expected, evidence };
}

export async function runLibrary(
  artifacts: Parameters<typeof runPrograms>[0],
  env: NodeJS.ProcessEnv,
  probes: ReturnType<typeof libraryProbes>,
  library: ReturnType<typeof prepareLibrary>,
  include: string
) {
  const results = new Map<string, Awaited<ReturnType<typeof runPrograms>>[number]>();
  // Each portable DOM job starts a private browser, unlike a plain Node worker.
  for (const browser of [false, true]) {
    const programs = probes.programs.filter((p) => Boolean(p.browser) === browser);
    if (!programs.length) {
      continue;
    }
    const jobs = Number(env.ZIRAN_COVERAGE_JOBS ?? 1);
    const rows = await runPrograms(
      { ...artifacts, javascript: { sources: library.sources, include, browser } },
      { ...env, ZIRAN_COVERAGE_JOBS: String(browser ? Math.min(jobs, 6) : jobs) },
      programs,
      library.expected
    );
    for (const row of rows) {
      results.set(row.id, row);
    }
  }
  return probes.programs.map(({ id, browser, feature }) => {
    const row = results.get(id);
    if (!row || row.feature !== feature) {
      throw Error(`Missing JavaScript result ${id}`);
    }
    return {
      ...row,
      id: `api/${id}`,
      reference: browser ? "chromium" : "node",
      expected: library.expected[id]
    };
  });
}
