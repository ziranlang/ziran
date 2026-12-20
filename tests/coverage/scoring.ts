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
