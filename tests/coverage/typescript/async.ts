import type { Probes } from "./probes.ts";

export function promises(p: Probes) {
  const cases = {
    Promise: "print(await new Promise<number>(resolve => resolve(4)));",
    "Promise.catch": "print(await Promise.reject(3).catch(e => e + 1));",
    "Promise.then": "print(await Promise.resolve(3).then(n => n + 1));",
    "Promise.finally":
      "let done = false; const n = await Promise.resolve(3).finally(() => { done = true; }); print(n, done);",
    "PromiseLike.then":
      "const x: PromiseLike<number> = Promise.resolve(5); print(await x.then(n => n * 2));",
    "PromiseConstructor.all":
      'print((await Promise.all([Promise.resolve(3), 4])).join(":"));',
    "PromiseConstructor.allSettled":
      "const r = await Promise.allSettled([3, Promise.reject(4)]); print(r[0].status, r[1].status);",
    "PromiseConstructor.any": "print(await Promise.any([Promise.reject(4), 5]));",
    "PromiseConstructor.race":
      "print(await Promise.race([Promise.resolve(6), Promise.resolve(7)]));",
    "PromiseConstructor.resolve": "print(await Promise.resolve(8));",
    "PromiseConstructor.reject":
      "try { await Promise.reject(9); } catch (e) { print(e); }",
    "PromiseConstructor.withResolvers":
      "const {promise, resolve} = Promise.withResolvers<number>(); resolve(4); print(await promise);",
    "PromiseWithResolvers.promise":
      "const pair: PromiseWithResolvers<number> = Promise.withResolvers(); pair.resolve(5); print(await pair.promise);",
    "PromiseWithResolvers.resolve":
      "const pair: PromiseWithResolvers<number> = Promise.withResolvers(); pair.resolve(6); pair.resolve(7); print(await pair.promise);",
    "PromiseWithResolvers.reject":
      "const pair: PromiseWithResolvers<number> = Promise.withResolvers(); pair.reject(8); try { await pair.promise; } catch (e) { print(e); }"
  };
  for (const [name, body] of Object.entries(cases)) {
    p.run(name, body, undefined, "", true);
  }
  p.run(
    "PromiseConstructor.prototype",
    "print(Object.getPrototypeOf(Promise.resolve(1)) === Promise.prototype);"
  );
  p.result(
    "PromiseConstructor.try",
    "Promise.try((n: number) => 2 * n, 4)",
    "Promise<number>"
  );
  for (const success of [true, false]) {
    const type = success ? "PromiseFulfilledResult" : "PromiseRejectedResult";
    const status = success ? "fulfilled" : "rejected";
    const value = success ? "Promise.resolve(4)" : "Promise.reject(8)";
    for (const key of ["status", success ? "value" : "reason"]) {
      p.run(
        `${type}.${key}`,
        `const [result] = await Promise.allSettled([${value}]); if (result.status === "${status}") print(result.${key});`,
        undefined,
        "",
        true
      );
    }
  }
}

export function errorsAndDisposal(p: Probes) {
  disposalPrograms(p);
  p.result(
    "Error.name",
    'value instanceof host.TypeError ? value.name : "other"',
    "string",
    "value: unknown, host: Window & typeof globalThis",
    "number"
  );
  p.result(
    "Error.message",
    'value instanceof host["RangeError"] ? value.message : "other"',
    "string",
    "value: unknown, host: Window & typeof globalThis",
    "number"
  );
  for (const name of [
    "Error",
    "EvalError",
    "RangeError",
    "ReferenceError",
    "SyntaxError",
    "TypeError",
    "URIError",
    "AggregateError"
  ]) {
    const init = `const e = new ${name}(${name === "AggregateError" ? "[3, 4], " : ""}"message");`;
    p.run(name, `${init} print(e.name, e.message);`);
    p.run(
      `${name}Constructor.prototype`,
      `${init} print(Object.getPrototypeOf(e) === ${name}.prototype);`
    );
  }
  p.run(
    "AggregateError.errors",
    'print(new AggregateError([3, 4], "oops").errors[1]);'
  );
  p.run(
    "ErrorOptions.cause",
    'const options: ErrorOptions = {cause: 7}; print(new Error("outer", options).cause);'
  );
  p.run("Error.cause", 'print(new Error("outer", {cause: "inner"}).cause);');
  p.run("Error.message", 'print(new Error("missing").message);');
  p.run(
    "Error.name",
    'const error = new Error(); error.name = "Custom"; print(error.name);'
  );
  p.run("Error.stack", 'print(new Error("missing").stack?.includes("missing"));');
  p.result(
    "ErrorConstructor.isError",
    "Error.isError(value)",
    "boolean",
    "value: unknown"
  );
  p.result("SuppressedError", 'new SuppressedError(1, 2, "both")', "SuppressedError");
  p.result(
    "SuppressedErrorConstructor.prototype",
    "SuppressedError.prototype",
    "SuppressedError"
  );
  for (const key of ["error", "suppressed"]) {
    // These fields are explicitly any. Check the required property on the
    // enclosing type rather than treating any as a precise inferred result.
    p.result(
      `SuppressedError.${key}`,
      "e",
      `{${key}: unknown}`,
      "e: SuppressedError",
      `{${key}: never}`
    );
  }
  for (const owner of ["DisposableStack", "AsyncDisposableStack"]) {
    const params = `stack: ${owner}`;
    p.result(owner, `new ${owner}()`, owner);
    p.result(`${owner}Constructor.prototype`, `${owner}.prototype`, owner);
    p.result(`${owner}.adopt`, "stack.adopt(5, n => { print(n); })", "number", params);
    p.result(`${owner}.defer`, "stack.defer(() => { print(1); })", "void", params);
    p.result(`${owner}.disposed`, "stack.disposed", "boolean", params);
    p.result(`${owner}.move`, "stack.move()", owner, params);
    p.result(
      `${owner}.use`,
      "stack.use(item)",
      "Disposable",
      `${params}, item: Disposable`
    );
  }
  p.result(
    "DisposableStack.dispose",
    "stack.dispose()",
    "void",
    "stack: DisposableStack"
  );
  p.result(
    "AsyncDisposableStack.disposeAsync",
    "stack.disposeAsync()",
    "Promise<void>",
    "stack: AsyncDisposableStack"
  );
}

function disposalPrograms(p: Probes) {
  p.run(
    "ErrorConstructor.isError",
    'print(Error.isError(new Error("x")), Error.isError({name:"Error"}));'
  );
  p.run(
    "PromiseConstructor.try",
    'print(await Promise.try((x:number)=>x+1, 2)); try { await Promise.try(()=>{throw "failed";}); } catch(e) {print(e);}',
    undefined,
    "",
    true
  );
  const init = 'const e=new SuppressedError("outer", "inner", "both");';
  p.run("SuppressedError", init + "print(e.name,e.message,e instanceof Error);");
  p.run(
    "SuppressedErrorConstructor.prototype",
    init + "print(Object.getPrototypeOf(e)===SuppressedError.prototype);"
  );
  for (const key of ["error", "suppressed"]) {
    p.run(`SuppressedError.${key}`, init + `print(e.${key});`);
  }
  for (const async of [false, true]) {
    const owner = async ? "AsyncDisposableStack" : "DisposableStack";
    const method = async ? "disposeAsync" : "dispose";
    const symbol = async ? "asyncDispose" : "dispose";
    const wait = async ? "await " : "";
    const close = `${wait}s.${method}();`;
    const stack = `const s=new ${owner}();`;
    const callbacks = 's.defer(()=>print("first")); s.defer(()=>print("second"));';
    const item = `const item={${async ? "async " : ""}[Symbol.${symbol}](){print("released");}};`;
    const test = (key: string, body: string) =>
      p.run(`${owner}.${key}`, stack + body, undefined, "", async);
    p.run(owner, stack + `print(s instanceof ${owner},s.disposed);`);
    p.run(
      `${owner}Constructor.prototype`,
      stack + `print(Object.getPrototypeOf(s)===${owner}.prototype);`
    );
    test("adopt", "print(s.adopt(7,n=>print(n+1)));" + close);
    test("defer", callbacks + close);
    test("disposed", "print(s.disposed);" + close + "print(s.disposed);");
    test(
      "move",
      callbacks +
        `const m=s.move();print(s.disposed,m.disposed);${close}${wait}m.${method}();`
    );
    test(
      "use",
      item +
        "print(s.use(item)===item);" +
        close +
        `{ ${wait}using resource=item;print(resource===item); }print("after");`
    );
    test(method, callbacks + close + close + "print(s.disposed);");
    test(
      `[Symbol.${symbol}]`,
      callbacks + `${wait}s[Symbol.${symbol}]();print(s.disposed);`
    );
    test(
      "[Symbol.toStringTag]",
      "print(s[Symbol.toStringTag],Object.prototype.toString.call(s));"
    );
  }
}
