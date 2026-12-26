import type { Case } from "./cases.ts";

export const futures: Case[] = [];
const pkg = "java.util.concurrent.",
  fn = "java.util.function.",
  cf = pkg + "CompletableFuture",
  stage = pkg + "CompletionStage",
  future = pkg + "Future",
  executor = pkg + "Executor",
  obj = "java.lang.Object",
  unit = pkg + "TimeUnit";
const create = `var a=new ${cf}<String>();`,
  ok = `var a=${cf}.completedFuture("lime");`,
  fail = `var a=${cf}.failedFuture(new RuntimeException("failed"));`,
  done = 'a.complete("lime");';

function add(owner: string, sig: string, setup: string, expression: string) {
  const api = owner + "." + sig;
  futures.push({
    api,
    id: "future-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

for (const owner of [cf, future]) {
  const typed = owner === cf ? "" : `${future}<String> b=a;`,
    v = typed ? "b" : "a";
  for (const [method, body] of [
    ["isCancelled", "a.cancel(true);"],
    ["isDone", done],
    ["resultNow", done],
    ["state", `boolean running=${v}.state()==${future}.State.RUNNING;` + done],
    ["exceptionNow", 'a.completeExceptionally(new RuntimeException("failed"));']
  ]) {
    add(
      owner,
      method + "()",
      create + typed + body,
      `${v}.${method}()` +
        (method === "state"
          ? `.name()+"/"+running+"/"+(${v}.state()==${future}.State.SUCCESS)`
          : method === "exceptionNow"
            ? "!=null"
            : "")
    );
  }
  add(
    owner,
    "cancel(boolean)",
    create + typed,
    `${v}.cancel(true)+"/"+a.isCancelled()`
  );
  for (const timed of [false, true]) {
    add(
      owner,
      `get(${timed ? "long," + unit : ""})`,
      create +
        typed +
        done +
        `String result="";try{result=${v}.get(${timed ? "0," + unit + ".SECONDS" : ""});}catch(Exception ex){throw new RuntimeException("get failed");}`,
      "result"
    );
  }
}
for (const [sig, pre, expr] of [
  ["CompletableFuture()", create, "a.isDone()"],
  ["complete(" + obj + ")", create + done, 'a.complete("other")+"/"+a.join()'],
  [
    "completeExceptionally(java.lang.Throwable)",
    create + 'a.completeExceptionally(new RuntimeException("x"));',
    "a.isCompletedExceptionally()"
  ],
  ["isCompletedExceptionally()", fail, "a.isCompletedExceptionally()"],
  ["getNow(" + obj + ")", create, 'a.getNow("empty")'],
  [
    "getNumberOfDependents()",
    create + 'var b=a.thenApply(x->x+"!");var c=a.thenApply(x->x+"?");',
    "a.getNumberOfDependents()"
  ],
  ["obtrudeValue(" + obj + ")", ok + 'a.obtrudeValue("changed");', "a.join()"],
  [
    "obtrudeException(java.lang.Throwable)",
    ok + 'a.obtrudeException(new RuntimeException("x"));',
    "a.isCompletedExceptionally()"
  ],
  ["join()", ok, "a.join()"],
  ["copy()", ok + 'var b=a.copy();a.obtrudeValue("other");', "b.join()"],
  [
    "minimalCompletionStage()",
    ok,
    "a.minimalCompletionStage().toCompletableFuture().join()"
  ],
  ["newIncompleteFuture()", ok, "a.newIncompleteFuture().isDone()"],
  ["defaultExecutor()", ok, "a.defaultExecutor()!=null"],
  [
    "allOf(" + cf + "[])",
    create +
      `var b=${cf}.allOf(a,${cf}.completedFuture("x"));boolean before=b.isDone();` +
      done,
    'before+"/"+b.isDone()'
  ],
  [
    "anyOf(" + cf + "[])",
    create + `var b=${cf}.anyOf(a,${cf}.completedFuture("x"));` + done,
    "b.join()"
  ]
]) {
  add(cf, sig, pre, expr);
}
for (const end of ["Future", "Stage"]) {
  add(
    cf,
    `completed${end}(${obj})`,
    "",
    `${cf}.completed${end}("abc").toCompletableFuture().join()`
  );
  add(
    cf,
    `failed${end}(java.lang.Throwable)`,
    "",
    `${cf}.failed${end}(new RuntimeException("failed")).toCompletableFuture().isCompletedExceptionally()`
  );
}
for (const owner of [cf, stage]) {
  const target = owner === cf ? "a" : "s",
    decl = owner === cf ? "" : `${stage}<String> s=a;`;
  add(
    owner,
    "toCompletableFuture()",
    ok + decl,
    `${target}.toCompletableFuture().join()`
  );
  for (const [name, param, lambda] of [
    ["thenApply", "Function", 'x->x+"!"'],
    ["thenAccept", "Consumer", "x->{log[0]=x;}"],
    ["thenRun", "Runnable", '()->{log[0]="ran";}'],
    ["thenCombine", "BiFunction", '(x,y)->x+"-"+y'],
    ["thenAcceptBoth", "BiConsumer", "(x,y)->{log[0]=x+y;}"],
    ["runAfterBoth", "Runnable", '()->{log[0]="both";}'],
    ["applyToEither", "Function", 'x->x+"!"'],
    ["acceptEither", "Consumer", "x->{log[0]=x;}"],
    ["runAfterEither", "Runnable", '()->{log[0]="either";}'],
    ["thenCompose", "Function", `x->${cf}.completedFuture(x+"!")`],
    ["exceptionally", "Function", 'e->"recovered"'],
    ["exceptionallyCompose", "Function", `e->${cf}.completedFuture("recovered")`],
    ["handle", "BiFunction", '(x,e)->e==null?x+"!":"failed"'],
    ["whenComplete", "BiConsumer", "(x,e)->{log[0]=x;}"]
  ]) {
    const two =
        name.includes("Either") || name.includes("Both") || name === "thenCombine",
      err = name.startsWith("exceptionally"),
      log = param.includes("Consumer") || param === "Runnable";
    for (const mode of [0, 1, 2]) {
      const m = name + (mode ? "Async" : ""),
        sig = `${m}(${two ? stage + "," : ""}${param === "Runnable" ? "java.lang." : fn}${param}${mode === 2 ? "," + executor : ""})`;
      const init =
        create +
        decl +
        'String[] log=new String[]{""};' +
        (two ? `var b=${cf}.completedFuture("pear");` : "") +
        `var z=${target}.${m}(${two ? "b," : ""}${lambda}${mode === 2 ? ",a.defaultExecutor()" : ""});` +
        (err ? 'a.completeExceptionally(new RuntimeException("error"));' : done);
      add(
        owner,
        sig,
        init + (log ? "z.toCompletableFuture().join();" : ""),
        log ? "log[0]" : "z.toCompletableFuture().join()"
      );
    }
  }
}
for (const mode of [false, true]) {
  for (const name of ["runAsync", "supplyAsync", "completeAsync"]) {
    const run = name === "runAsync";
    const sig = `${name}(${run ? "java.lang.Runnable" : fn + "Supplier"}${mode ? "," + executor : ""})`;
    const call =
      (name === "completeAsync" ? "a" : cf) +
      `.${name}(${run ? '()->{log[0]="ran";}' : '()->"value"'}${mode ? ",a.defaultExecutor()" : ""}).join()`;
    add(
      cf,
      sig,
      create + 'String[] log=new String[]{""};' + (run ? call + ";" : ""),
      run ? "log[0]" : call
    );
  }
}
