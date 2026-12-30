// The adapter selects this interpreter for resource and grammar tests.
// It can also count assertions for synchronous scripts.
import { resourceAssertions } from "./resource-engine.ts";
import fs from "node:fs";
import path from "node:path/posix";
import type { Graph } from "./resolve-module.ts";
import {
  Agent,
  FinishLoadingImportedModule,
  ManagedRealm,
  NumberValue,
  ObjectValue,
  R,
  ThrowCompletion,
  ValueOfNormalCompletion,
  createTest262Intrinsics,
  inspect,
  setSurroundingAgent,
  skipDebugger
} from "@engine262/engine262";
import { counted, counter } from "./assertions.ts";

// A deferred module must be loaded before evaluation. Require the exact
// SyntaxError from the requested dependency to reject LoadRequestedModules.
// The pinned resolution negative has one direct deferred source dependency.
function deferredResolution({ id, source, dependencies }: Graph) {
  let failed: { dependency: string; error: ObjectValue } | undefined;
  const agent = new Agent({
    hostHooks: {
      HostLoadImportedModule(referrer, request, _host, payload) {
        if (
          referrer.HostDefined?.specifier !== id ||
          request.Phase !== "defer" ||
          request.Attributes.length ||
          !/^\.\.?\//.test(request.Specifier)
        ) {
          throw Error("Expected a direct deferred JavaScript import");
        }
        const dependency = path.join(path.dirname(id), request.Specifier);
        const text = dependencies[dependency];
        if (typeof text !== "string" || dependency === id) {
          throw Error("Missing deferred dependency");
        }
        const result = realm.compileModule(text, { specifier: dependency });
        if (
          result instanceof ThrowCompletion &&
          skipDebugger(result.Value.GetPrototypeOf()) ===
            realm.Intrinsics["%SyntaxError.prototype%"]
        ) {
          failed = { dependency, error: result.Value };
        }
        FinishLoadingImportedModule(referrer, request, payload, result);
      }
    }
  });
  setSurroundingAgent(agent);
  const realm = new ManagedRealm({ specifier: id });
  const entry = realm.compileModule(source, { specifier: id });
  if (entry instanceof ThrowCompletion) {
    throw Error("Invalid deferred import entry");
  }
  const main = ValueOfNormalCompletion(entry);
  if (main.RequestedModules.length !== 1) {
    throw Error("Expected one module request");
  }
  const leave = realm.pushTopContext();
  try {
    const loading = main.LoadRequestedModules();
    agent.eventLoop.runOnce();
    if (
      !failed ||
      loading.PromiseState !== "rejected" ||
      loading.PromiseResult !== failed.error
    ) {
      throw Error("Deferred dependency did not reject with SyntaxError");
    }
    return { dependency: failed.dependency };
  } finally {
    leave?.();
  }
}

const input = JSON.parse(fs.readFileSync(0, "utf8"));
if (input.deferredResolution) {
  console.log(JSON.stringify(deferredResolution(input)));
} else if (input.parse) {
  // Compile the original Script or Module without linking or evaluating it.
  // Only the realm's own syntax error can establish a negative reference.
  setSurroundingAgent(new Agent({ features: input.decorators ? ["decorators"] : [] }));
  const realm = new ManagedRealm({});
  const result =
    input.parse === "module"
      ? realm.compileModule(input.source)
      : realm.compileScript(input.source);
  if (
    !(result instanceof ThrowCompletion) ||
    !(result.Value instanceof ObjectValue) ||
    skipDebugger(result.Value.GetPrototypeOf()) !==
      realm.Intrinsics["%SyntaxError.prototype%"]
  ) {
    throw Error("Reference did not reject with SyntaxError");
  }
  console.log("SyntaxError");
} else if (input.resource || input.specGraph) {
  console.log(resourceAssertions(input));
} else {
  const { source, harness, helpers } = input;
  // The default agent enables proposals from stage 3 onward.
  setSurroundingAgent(
    new Agent(input.immutable ? { features: ["immutable-arraybuffer"] } : {})
  );
  const realm = new ManagedRealm({});

  function inRealm<T>(action: () => T) {
    const leave = realm.pushTopContext();
    try {
      return action();
    } finally {
      leave?.();
    }
  }

  function run(body: string) {
    const completion = realm.evaluateScriptSkipDebugger(body);
    if (completion instanceof ThrowCompletion) {
      // Upstream source stays in the cache. Publish the diagnostic only.
      console.error(inRealm(() => inspect(completion.Value)));
      process.exit(1);
    }
    return completion;
  }

  inRealm(() => createTest262Intrinsics(realm, false));
  if (helpers) {
    run(helpers);
  } else {
    run(harness["harness/sta.js"]);
    run(harness["harness/assert.js"]);
    run(counter);
  }
  const count = ValueOfNormalCompletion(
    run(helpers ? source + "\n__checks;" : counted(source))
  );
  if (!(count instanceof NumberValue)) {
    throw Error("The assertion counter is not a number");
  }
  console.log(R(count));
}
