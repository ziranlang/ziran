const log = [];
const go = (n, o) =>
  scheduler.postTask(() => {
    log.push(n);
  }, o);
const c = new TaskController({ priority: "background" });
await Promise.all([
  go("bg", { priority: "background" }),
  go("uv"),
  go("ub", { priority: "user-blocking" }),
  go("sig", { signal: c.signal }),
  go("uv2"),
  scheduler.yield().then(() => log.push("yield")),
  (c.setPriority("user-blocking"), 0)
]);
print(log.join());
const j = TaskSignal.any([c.signal], { priority: c.signal });
j.onprioritychange = (e) => print(e.type, e.previousPriority, j.priority, e.isTrusted);
c.setPriority("background");
await scheduler
  .postTask(() => {
    throw new RangeError("x");
  })
  .catch((e) => print(e.name));
const p = scheduler.postTask(() => 1, { delay: 50, signal: c.signal });
c.abort();
await p.catch((e) => print(e.name, j.aborted));
print(await scheduler.postTask(async () => 5), scheduler + "");
