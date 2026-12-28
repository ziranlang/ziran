// The adapter selects this interpreter for resource and grammar tests.
// It can also count assertions for synchronous scripts.
import { resourceAssertions } from "./resource-engine.ts";
import fs from "node:fs";
import {
  Agent,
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

const input = JSON.parse(fs.readFileSync(0, "utf8"));
if (input.parse) {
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
} else if (input.resource) {
  console.log(resourceAssertions(input));
} else {
  const { source, harness, helpers } = input;
  // The default agent enables proposals from stage 3 onward.
  setSurroundingAgent(new Agent());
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
