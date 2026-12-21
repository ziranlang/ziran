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
