// The inventory suite also runs tests with includes and non-SameValue checks.
// Keep the actual Test262 comparisons and their failure paths on both sides.
import { targetAgentHost } from "./agents.ts";
import type { Dependencies } from "./resource-files.ts";

export type ScriptCase = {
  source: string;
  raw?: "script" | "module" | "eval-error";
  includes?: string[];
  strict?: boolean;
  async?: boolean;
  canBlock?: boolean;
  timerAgent?: boolean;
  workerAgent?: boolean;
  collector?: boolean;
  htmlDDA?: boolean;
  moduleSourceIntrinsic?: boolean;
  moduleSourceGraph?: boolean;
  module?: boolean;
  dependencies?: Dependencies;
  resource?: boolean;
  specGraph?: boolean;
  immutable?: boolean;
  throws?: string;
};

export function countedAssertions(source: string) {
  // Each pattern identifies exactly one successful return in pinned assert.js.
  // Never count the unreachable returns following a thrown Test262Error.
  for (const pattern of [
    /if \(mustBeTrue === true\) \{\s*return;/g,
    /if \(assert\._isSameValue\(actual, expected\)\) \{\s*return;/g,
    /if \(!assert\._isSameValue\(actual, unexpected\)\) \{\s*return;/g,
    /return;(?=\s*\}\s*message \+= 'Expected a ' \+ expectedErrorConstructor\.name)/g,
    /if \(result\) return;/g
  ]) {
    if (source.match(pattern)?.length !== 1) {
      throw Error(`Unexpected Test262 assertion implementation ${pattern}`);
    }
    source = source.replace(pattern, (match) =>
      match.replace("return;", "{ __checks++; return; }")
    );
  }
  return `let __checks = 0;\n${source}`;
}

// The pinned SpiderMonkey shell helpers install their exports on the Script
// global. A compiled entry point has neither a Script receiver nor a global
// environment record. Run the original helper with its receiver and expose
// only the bindings it actually installs to the enclosing test program.
function shellHelper(source: string) {
  if (!source.trimEnd().endsWith("})(this);")) {
    return source;
  }
  const names = [...source.matchAll(/^\s*global(?:This)?\.(\w+) = /gm)].map(
    (match) => match[1]
  );
  if (!names.length || !source.includes("(function(global) {")) {
    throw Error("Unexpected Test262 global helper");
  }
  return `;(function() {\n${source}\n}).call(globalThis);\nconst { ${names.join(", ")} } = globalThis;`;
}

export function scriptHarness(
  harness: Record<string, string>,
  includes: string[],
  target: "reference" | "ziran" = "reference"
) {
  return [...new Set(["sta.js", "assert.js", ...includes])]
    .map((name) => {
      const source = harness[`harness/${name}`];
      if (!source) {
        throw Error(`Missing Test262 helper ${name}`);
      }
      if (name === "assert.js") {
        return countedAssertions(source);
      }
      // It takes the source text or a native function. Either is one assertion.
      if (name === "nativeFunctionMatcher.js") {
        const accepted = "assertNativeFunction(fn, expected);";
        if (source.split(accepted).length !== 2) {
          throw Error("Unexpected Test262 native function helper");
        }
        return source.replace(accepted, `${accepted}\n    __checks++;`);
      }
      // The upstream helper reads this.setTimeout at script scope. A
      // compiled main has no receiver. Preserve the helper's global this.
      if (target === "ziran" && name === "atomicsHelper.js") {
        return `;(function() {\n${source}\n}).call(globalThis);`;
      }
      return target === "ziran" && name.startsWith("sm/")
        ? shellHelper(source)
        : source;
    })
    .join("\n");
}

// Use the same function boundary and directive in each engine. Script-level
// `this` is the global object even for a strict body.
export function scriptBody({ source, strict, module, throws }: ScriptCase) {
  if (module) {
    return source;
  }
  const call = /\bthis\b/.test(source) ? ".call(globalThis)" : "()";
  const invoke = `__test262${call}`;
  if (
    throws &&
    ![
      "TypeError",
      "ReferenceError",
      "SyntaxError",
      "RangeError",
      "Test262Error"
    ].includes(throws)
  ) {
    throw Error(`Unknown Test262 exception ${throws}`);
  }
  const check = throws
    ? `assert.throws(${throws}, function(){ ${invoke}; });`
    : invoke + ";";
  return `function __test262() {\n${strict ? '"use strict";' : ""}\n${source}\n}\n${check}`;
}

// A number printed by the test itself is not an asynchronous completion.
const completion = "Test262:AsyncTestComplete:";

// Raw programs install no assertions. Only a successful process with no
// output has this completion, even if a failing program prints a count.
export function rawCompletion(output: string) {
  if (output !== "") {
    throw Error("Unexpected output from raw Test262 program");
  }
  return "0";
}

// Indirect eval parses the exact input as a separate Script. Keep the
// observer outside it so no prefix changes first-line HTML comment syntax.
// Stderr can look identical for a thrown string and a real EvalError.
export function rawEvalErrorProgram(source: string) {
  return `const prototype = EvalError.prototype;
    try {
      (0, eval)(${JSON.stringify(source)});
    } catch (error) {
      if (!Error.isError(error) || Object.getPrototypeOf(error) !== prototype ||
          typeof error.message !== "string") throw error;
      print(JSON.stringify(error.message));
      return;
    }
    throw Error("Raw script completed without EvalError");`;
}

// Require one message with the exact reference bytes. This also distinguishes
// the guest's exception from an engine failure to evaluate unknown source.
export function rawEvalErrorMessage(output: string) {
  const value = JSON.parse(output);
  if (typeof value !== "string" || output !== JSON.stringify(value) + "\n") {
    throw Error("Invalid raw EvalError observation");
  }
  return value;
}

export function test262Count(output: string, async: boolean) {
  const value =
    async && output.startsWith(completion) ? output.slice(completion.length) : output;
  if (
    (async && value === output) ||
    !/^(?:0|[1-9]\d*)$/.test(value) ||
    !Number.isSafeInteger(+value)
  ) {
    throw Error(`Invalid assertion count ${JSON.stringify(output)}`);
  }
  return value;
}

// A non-callable collection would let tests expecting TypeError pass for the
// wrong reason. Test262 requires the zero-argument call to return null.
export const checkDocumentAll = `if (!($262.IsHTMLDDA instanceof HTMLAllCollection) || $262.IsHTMLDDA() !== null) {
  throw Error("Missing callable document.all");
}\n`;

// Reject an absent wait function before assert.throws can mistake it for
// a correctly implemented non-blocking Window agent.
export const checkWindowAgent = `if (document.defaultView !== window ||
    typeof SharedArrayBuffer !== "function" || typeof Atomics.wait !== "function") {
  throw Error("Missing Window Atomics host");
}\n`;

// Each comment has one way to match, so that a long test takes no longer than its text.
const directive =
  /^(?:\s|\/\/.*(?:\n|$)|\/\*(?:[^*]|\*(?!\/))*\*\/)*["']use strict["']/;

// A script's own variables and functions belong to the global object. Indirect evals,
// functions of the Function constructor and the global this can see them there, and so
// can the helpers in these files or those that use a host function of the test.
// A directive of sloppy source needs its place at the start of a function.
const globalHelpers = ["fnGlobalObject.js", "sm/non262-strict-shell.js"];

function needsScript({ source, strict, module, throws, includes }: ScriptCase) {
  const code = source.replace(/\/\*[^]*?\*\/|\/\/.*/g, "");
  return (
    !module &&
    !throws &&
    (strict !== false || !directive.test(source)) &&
    (includes?.some((name) => globalHelpers.includes(name)) ||
      /^(?:var \$262|function \$DONE)\b|\b(?:eval|evalScript|Function|this|globalThis)\b/m.test(
        code
      ))
  );
}

// The reference engines run the same tests as scripts and the others in a function.
export function referenceScript(item: ScriptCase) {
  if (!needsScript(item)) {
    return scriptBody(item);
  }
  return (item.strict === false ? "" : '"use strict";\n') + item.source;
}

export function scriptProgram(item: ScriptCase, helpers: string) {
  const text = helpers + item.source;
  // atomicsHelper binds getReport at setup. Fail closed if a test actually
  // attempts to consume a report from another agent.
  const agent = item.timerAgent
    ? `agent: {
        monotonicNow() { return performance.now(); },
        getReport() { throw new Error("Worker reports require multiple agents"); }
      },`
    : "";
  const collector = item.collector
    ? `gc() {
        const used = __collectHeap();
        if (!Number.isFinite(used)) throw new Error("Invalid heap size after collection");
        __collected = true;
      },`
    : "";
  const moduleSource = item.moduleSourceIntrinsic
    ? "AbstractModuleSource: Object.getPrototypeOf(WebAssembly.Module),"
    : "";
  // Making realms retains the whole library, so a program that makes none has no way to.
  const realms = /createRealm|\\u/.test(text);
  const host = /\$262|\\u/.test(text)
    ? `const $262 = {
    ${agent}${collector}${moduleSource}${item.htmlDDA ? "IsHTMLDDA: document.all," : ""}
    evalScript: runScript,
    ${text.includes("$262.global") ? "global: globalThis," : ""}
    ${realms ? "createRealm() {return {global: createRealm()};}," : ""}
    detachArrayBuffer(buffer) { if (!buffer.detached) buffer.transfer(); }
  };`
    : "";
  const finish = item.workerAgent ? "$262.agent.finish();" : "";
  const done = item.async
    ? `function $DONE(error) {
    if (error) { print("Test262:AsyncTestFailure"); throw error; }
    ${finish}print("${completion}" + __checks);
  }
  ${item.includes?.includes("asyncHelpers.js") ? "globalThis.$DONE = $DONE;" : ""}`
    : "";
  const documentCheck = item.htmlDDA
    ? checkDocumentAll
    : item.canBlock === false
      ? checkWindowAgent
      : "";
  const before = item.collector ? "let __collected = false;\n" : "";
  const after = item.collector
    ? 'if (!__collected) throw Error("Missing Test262 collection");\n'
    : "";
  const script = needsScript(item);
  const program = `${before}${host}\n${item.workerAgent ? targetAgentHost : ""}${documentCheck}${done}\n${helpers}\n${script ? item.source : scriptBody(item)}\n${after}${item.async ? "" : finish + "print(__checks);"}`;
  // A module entry would impose strict grammar on every nested function.
  // Compile the complete noStrict program as a literal Function with its own
  // directive prologue. The compiler links the files that import() names in the text.
  if (item.module || (item.strict !== false && !script)) {
    return program;
  }
  // Even a reference passed as an unused argument retains the realm library.
  // Keep the same host decision as the code emitted above, including escapes.
  const bindings = ["print"];
  if (host && realms) {
    bindings.push("createRealm");
  }
  if (item.collector) {
    bindings.push("__collectHeap");
  }
  if (script) {
    const text = (item.strict === false ? "" : '"use strict";\n') + program;
    return `Object.assign(globalThis, { ${bindings.join(", ")} });
runScript(${JSON.stringify(text)});`;
  }
  const parameters = bindings.map((name) => JSON.stringify(name));
  return `Function(${parameters.join(", ")}, ${JSON.stringify(program)})(${bindings.join(", ")});`;
}
