import { registerLibrary } from "./registrations.ts";
import { baseProbes } from "../typescript/suite.ts";
import { prepareProfiles, runProfiles } from "../typescript/profiles.ts";

export { gpuBrowser } from "../typescript/profiles.ts";

export function libraryProbes(limit: number, selected?: Set<string>) {
  const probes = baseProbes();
  const sharedCount = probes.programs.length;
  registerLibrary(probes);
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
  return prepareProfiles(directory, env, referenceNode, version, probes, "JavaScript");
}

export async function runLibrary(
  artifacts: Parameters<typeof runProfiles>[0],
  env: NodeJS.ProcessEnv,
  probes: ReturnType<typeof libraryProbes>,
  library: ReturnType<typeof prepareLibrary>,
  include: string
) {
  const rows = await runProfiles(artifacts, env, probes, library, include);
  return probes.programs.map(({ id, browser, portableBrowserReference }, index) => ({
    ...rows[index],
    id: `api/${id}`,
    reference: portableBrowserReference
      ? "node+chromium-secure"
      : browser
        ? "chromium"
        : "node",
    expected: library.expected[id]
  }));
}
