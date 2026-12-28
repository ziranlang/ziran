// The adapter selects this interpreter directly for declared resource tests.
// It can also count assertions for synchronous scripts.
import { resourceAssertions } from "./resource-engine.ts";
import fs from "node:fs";
import {
  Agent,
  ManagedRealm,
  NumberValue,
  R,
  ThrowCompletion,
  ValueOfNormalCompletion,
  createTest262Intrinsics,
  inspect,
  setSurroundingAgent
} from "@engine262/engine262";
import { counted, counter } from "./assertions.ts";

const input = JSON.parse(fs.readFileSync(0, "utf8"));
if (input.resource) {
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
