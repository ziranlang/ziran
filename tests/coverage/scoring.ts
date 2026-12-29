export const percent = (n: number, total: number) =>
  total ? Number(((100 * n) / total).toFixed(2)) : 0;

type Category = {
  total: number;
  tested: number;
  passing: number;
  failing: number;
  untested: number;
  tested_percent: number;
};

export function categoryCounts(features: { category: string; status: string }[]) {
  const groups = new Map<string, Category>();
  for (const { category, status } of features) {
    let group = groups.get(category);
    if (!group) {
      group = {
        total: 0,
        tested: 0,
        passing: 0,
        failing: 0,
        untested: 0,
        tested_percent: 0
      };
      groups.set(category, group);
    }
    group.total++;
    if (status === "pass") {
      group.passing++;
    }
    if (status === "fail") {
      group.failing++;
    }
    if (status === "untested") {
      group.untested++;
    }
  }
  for (const group of groups.values()) {
    group.tested = group.total - group.untested;
    group.tested_percent = percent(group.tested, group.total);
  }
  return Object.fromEntries(groups);
}

// A diagnostic rejection can satisfy a negative case without executing a backend.
type Counts = {
  passed: number;
  failed: number;
  rejected?: number;
  unresolved?: number;
};

export function backendCounts(results: { backends?: Record<string, string> }[]) {
  const counts: Record<string, Counts> = Object.create(null);
  for (const result of results) {
    for (const [backend, status] of Object.entries(result.backends ?? {})) {
      const row = (counts[backend] ??= { passed: 0, failed: 0 });
      if (status === "pass") {
        row.passed++;
      } else if (status === "fail") {
        row.failed++;
      } else {
        const key = status === "reject" ? "rejected" : "unresolved";
        row[key] = (row[key] ?? 0) + 1;
      }
    }
  }
  return counts;
}

// Count runner attempts separately from failures before execution. The suite
// supplies the common corpus, profile and sample denominators.
export function executionCounts(results: { backends?: Record<string, string> }[]) {
  const counts = backendCounts(results);
  return Object.fromEntries(
    ["zx", "portable", "native"].map((name) => {
      const { passed = 0, failed = 0, unresolved = 0 } = counts[name] ?? {};
      const attempted = passed + failed + unresolved;
      return [
        name,
        { attempted, notRun: results.length - attempted, passed, failed, unresolved }
      ];
    })
  );
}

// Declaration checks can reject an invalid API, but accepting a declaration
// alone is no evidence that the corresponding object exists at runtime.
export function featureStatus(
  suite: string,
  id: string,
  cases: { status: string; backends?: Record<string, string> }[]
) {
  if (cases.some((row) => row.status === "fail")) {
    return "fail";
  }
  if (!cases.length || cases.some((row) => row.status !== "pass")) {
    return "untested";
  }
  if (
    suite === "typescript" &&
    id.startsWith("library/") &&
    !cases.some((row) => row.backends?.zx === "pass")
  ) {
    return "untested";
  }
  return "pass";
}

// A suite program that doesn't build fails every case of its backend alike, and then
// the suite says nothing about it. One case's own build failure is a normal result.
const buildSteps = new Set(["compile", "compiler", "nativeBuild"]);

export function silentBackends(
  results: { status: string; backends?: Record<string, string>; detail?: string }[]
) {
  const silent = Object.entries(backendCounts(results))
    .filter(
      ([name, counts]) =>
        !buildSteps.has(name) && counts.failed && !counts.passed && !counts.rejected
    )
    .map(([backend, { failed }]) => ({ backend, failed }));
  const failures = results.filter((result) => result.status === "fail");
  if (!silent.length && failures.length && failures.length === results.length) {
    silent.push({ backend: "any program", failed: failures.length });
  }
  return silent.map(({ backend, failed }) => {
    const detail =
      failures.find((result) => result.backends?.[backend] === "fail")?.detail ??
      failures[0]?.detail ??
      "";
    const own = detail.indexOf(`${backend}: `);
    const reason = own < 0 ? detail : detail.slice(own + backend.length + 2);
    return `NO RESULT from ${backend}: all ${failed} cases fail. First error: ${reason.split("\n")[0].slice(0, 350)}`;
  });
}

type Expected = {
  passes: number;
  backends: Record<string, number>;
  known: string[];
};

// Compare a run with expected.json, written from the last published runs. A known
// failure is "case" for every backend or "case backend" for one of them. A sample or
// a chosen case can't reach the full counts, so WHOLE is false for those.
export function compareExpected(
  results: { id: string; status: string; backends?: Record<string, string> }[],
  expected: Expected | undefined,
  whole: boolean
) {
  const known = new Set(expected?.known);
  const seen = new Set<string>();
  const worse: string[] = [];
  const better: string[] = [];
  for (const { id, status, backends = {} } of results) {
    const failing = Object.keys(backends).filter((name) => backends[name] === "fail");
    const names = failing.length ? failing.map((name) => `${id} ${name}`) : [id];
    if (status === "fail") {
      worse.push(...names.filter((name) => !known.has(id) && !known.has(name)));
      names.forEach((name) => seen.add(known.has(id) ? id : name));
    }
    seen.add(`ran ${id}`);
  }
  for (const name of known) {
    if (!seen.has(name) && seen.has(`ran ${name.split(" ")[0]}`)) {
      better.push(name);
    }
  }
  const counts = backendCounts(results);
  const fewer = [];
  if (whole && expected) {
    const passed = results.filter((result) => result.status === "pass").length;
    if (passed < expected.passes) {
      fewer.push(`${passed} passes, expected ${expected.passes}`);
    }
    for (const [name, count] of Object.entries(expected.backends)) {
      if ((counts[name]?.passed ?? 0) < count) {
        fewer.push(`${name}: ${counts[name]?.passed ?? 0} passes, expected ${count}`);
      }
    }
  }
  return { worse, better, fewer };
}

// Prints the differences from expected.json. Returns whether the run is as good.
export function reportExpected(
  name: string,
  results: Parameters<typeof compareExpected>[0],
  expected: Expected | undefined,
  whole: boolean
) {
  const { worse, better, fewer } = compareExpected(results, expected, whole);
  for (const text of fewer) {
    console.error(`${name}: FEWER PASSES: ${text}`);
  }
  for (const id of worse.slice(0, 20)) {
    console.error(`${name}: NEW FAILURE: ${id}`);
  }
  if (worse.length > 20) {
    console.error(`${name}: and ${worse.length - 20} more new failures`);
  }
  for (const id of better) {
    console.error(`${name}: NOW PASSES: ${id}. Remove it from expected.json`);
  }
  return !worse.length && !fewer.length;
}
