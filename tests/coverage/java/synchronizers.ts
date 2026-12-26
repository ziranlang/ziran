import type { Case } from "./cases.ts";

export const synchronizers: Case[] = [];
const concurrent = "java.util.concurrent.",
  locks = concurrent + "locks.",
  unit = concurrent + "TimeUnit",
  time = "0," + unit + ".MILLISECONDS",
  timed = "long," + unit;

function check(owner: string, sig: string, setup: string, expression: string) {
  const api = owner + "." + sig;
  synchronizers.push({
    api,
    id: "synchronizer-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

const attempt = (s: string) =>
  `try{${s};}catch(Exception ex){throw new RuntimeException("synchronization failed");}`;
for (const kind of [
  "ReentrantLock",
  "Lock",
  "ReentrantReadWriteLock.ReadLock",
  "ReentrantReadWriteLock.WriteLock"
]) {
  const owner = locks + kind,
    read = kind.endsWith("ReadLock"),
    view = kind.includes("."),
    iface = kind === "Lock";
  const init = view
    ? `var parent=new ${locks}ReentrantReadWriteLock();var a=parent.${read ? "readLock" : "writeLock"}();`
    : `${iface ? owner : "var"} a=new ${locks}ReentrantLock(true);`;
  const count = read
    ? "parent.getReadHoldCount()"
    : iface
      ? "concrete.getHoldCount()"
      : "a.getHoldCount()";
  const pre = iface
    ? `var concrete=new ${locks}ReentrantLock();${owner} a=concrete;`
    : init;
  const add = (sig: string, body: string, expr = count) =>
    check(owner, sig, pre + body, expr);
  add("lock()", "a.lock();a.lock();");
  add("unlock()", "a.lock();a.lock();a.unlock();");
  add("lockInterruptibly()", attempt("a.lockInterruptibly()"));
  add("tryLock()", "", `a.tryLock()+"/"+${count}`);
  add(
    `tryLock(${timed})`,
    "boolean ok=false;" + attempt(`ok=a.tryLock(${time})`),
    `ok+"/"+${count}`
  );
  if (!read) {
    add("newCondition()", "", "a.newCondition()!=null");
  }
  if (!read && !iface) {
    add("getHoldCount()", "a.lock();a.lock();");
    add("isHeldByCurrentThread()", "a.lock();", "a.isHeldByCurrentThread()");
  }
}
for (const type of ["ReentrantLock", "ReentrantReadWriteLock"]) {
  const owner = locks + type,
    dual = type !== "ReentrantLock";
  const init = `var a=new ${owner}(true);`,
    writer = dual ? "a.writeLock()" : "a";
  const add = (sig: string, expr: string, extra = "") =>
    check(owner, sig, init + extra, expr);
  check(owner, `${type}()`, `var a=new ${owner}();`, "a.isFair()");
  add(`${type}(boolean)`, "a.isFair()");
  add("isFair()", "a.isFair()");
  add("hasQueuedThread(java.lang.Thread)", "a.hasQueuedThread(Thread.currentThread())");
  for (const m of [
    "getQueueLength",
    "hasQueuedThreads",
    ...(dual
      ? ["getWriteHoldCount", "isWriteLocked", "isWriteLockedByCurrentThread"]
      : ["isLocked"])
  ]) {
    add(m + "()", `a.${m}()`, writer + ".lock();");
  }
  for (const m of ["hasWaiters", "getWaitQueueLength"]) {
    add(
      `${m}(${locks}Condition)`,
      `a.${m}(c)`,
      `var c=${writer}.newCondition();${writer}.lock();`
    );
  }
  if (dual) {
    for (const m of ["getReadLockCount", "getReadHoldCount"]) {
      add(m + "()", `a.${m}()`, "a.readLock().lock();a.readLock().lock();");
    }
    for (const m of ["readLock", "writeLock"]) {
      add(m + "()", `a.${m}()==a.${m}()`);
      check(
        locks + "ReadWriteLock",
        m + "()",
        init + `${locks}ReadWriteLock b=a;`,
        `b.${m}()==a.${m}()`
      );
    }
  }
}
for (const m of ["signal", "signalAll"]) {
  check(
    locks + "Condition",
    m + "()",
    `var a=new ${locks}ReentrantLock();var c=a.newCondition();a.lock();c.${m}();`,
    "a.getWaitQueueLength(c)"
  );
}
{
  const owner = concurrent + "Semaphore",
    init = `var a=new ${owner}(5,true);`;
  const add = (sig: string, extra: string, expr = "a.availablePermits()") =>
    check(owner, sig, init + extra, expr);
  check(owner, "Semaphore(int)", `var a=new ${owner}(4);`, "a.availablePermits()");
  add("Semaphore(int,boolean)", "", "a.isFair()");
  for (const m of [
    "isFair",
    "hasQueuedThreads",
    "getQueueLength",
    "availablePermits"
  ]) {
    add(m + "()", "a.tryAcquire(2);", `a.${m}()`);
  }
  add("drainPermits()", "", 'a.drainPermits()+"/"+a.availablePermits()');
  for (const n of [0, 2]) {
    const arg = n ? "2" : "",
      t = n ? "int" : "";
    for (const m of ["acquire", "acquireUninterruptibly", "release"]) {
      add(
        `${m}(${t})`,
        m === "acquire" ? attempt(`a.acquire(${arg})`) : `a.${m}(${arg});`
      );
    }
    add(`tryAcquire(${t})`, "", `a.tryAcquire(${arg})+"/"+a.availablePermits()`);
    add(
      `tryAcquire(${n ? "int," : ""}${timed})`,
      "boolean ok=false;" + attempt(`ok=a.tryAcquire(${n ? "6," : ""}${time})`),
      'ok+"/"+a.availablePermits()'
    );
  }
}
{
  const owner = concurrent + "CountDownLatch",
    init = `var a=new ${owner}(2);`;
  for (const [sig, extra] of [
    ["CountDownLatch(int)", ""],
    ["countDown()", "a.countDown();"],
    ["getCount()", "a.countDown();a.countDown();a.countDown();"],
    ["await()", "a.countDown();a.countDown();" + attempt("a.await()")]
  ]) {
    check(owner, sig, init + extra, "a.getCount()");
  }
  check(
    owner,
    `await(${timed})`,
    init + "boolean ok=true;" + attempt(`ok=a.await(${time})`),
    "ok"
  );
}
{
  const owner = concurrent + "Phaser",
    init = `var a=new ${owner}(3);`;
  const add = (sig: string, extra: string, expr: string) =>
    check(owner, sig, init + extra, expr);
  check(owner, "Phaser()", `var a=new ${owner}();`, "a.getRegisteredParties()");
  add("Phaser(int)", "", "a.getUnarrivedParties()");
  for (const n of [0, 2]) {
    add(
      `Phaser(${owner}${n ? ",int" : ""})`,
      `var b=new ${owner}(a${n ? ",2" : ""});`,
      'a.getRegisteredParties()+"/"+b.getRegisteredParties()'
    );
  }
  for (const m of ["getParent", "getRoot"]) {
    add(m + "()", `var b=new ${owner}(a,2);`, `b.${m}()==a`);
  }
  for (const m of [
    "getRegisteredParties",
    "getArrivedParties",
    "getUnarrivedParties",
    "getPhase"
  ]) {
    add(m + "()", "a.arrive();a.arriveAndDeregister();", `a.${m}()`);
  }
  for (const m of ["register", "arrive", "arriveAndDeregister", "bulkRegister"]) {
    add(
      m === "bulkRegister" ? "bulkRegister(int)" : m + "()",
      `int phase=a.${m}(${m === "bulkRegister" ? 4 : ""});`,
      'phase+"/"+a.getRegisteredParties()+"/"+a.getUnarrivedParties()'
    );
  }
  for (const m of ["isTerminated", "forceTermination"]) {
    add(m + "()", "a.forceTermination();", 'a.isTerminated()+"/"+(a.getPhase()<0)');
  }
  add("arriveAndAwaitAdvance()", "a.arrive();a.arrive();", "a.arriveAndAwaitAdvance()");
  add("awaitAdvance(int)", "a.arrive();a.arrive();a.arrive();", "a.awaitAdvance(0)");
  for (const timedCall of [false, true]) {
    add(
      `awaitAdvanceInterruptibly(int${timedCall ? "," + timed : ""})`,
      "int phase=-1;a.arrive();a.arrive();a.arrive();" +
        attempt(`phase=a.awaitAdvanceInterruptibly(0${timedCall ? "," + time : ""})`),
      "phase"
    );
  }
}
