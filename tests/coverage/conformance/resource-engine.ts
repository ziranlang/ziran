import path from "node:path/posix";
import {
  Agent,
  AllocateImmutableArrayBuffer,
  CreateBytesModule,
  DataBlock,
  FinishLoadingImportedModule,
  IsImmutableBuffer,
  ManagedRealm,
  ModuleCache,
  NumberValue,
  R,
  Throw,
  ThrowCompletion,
  Value,
  ValueOfNormalCompletion,
  createTest262Intrinsics,
  inspect,
  setSurroundingAgent,
  skipDebugger,
  type AbstractModuleRecord,
  type PlainCompletion,
  type PromiseObject,
  type ValueCompletion
} from "@engine262/engine262";
import { resourceBytes, type Dependencies } from "./resource-files.ts";

type ResourceCase = {
  id: string;
  source: string;
  helpers: string;
  module: boolean;
  async: boolean;
  strict: boolean;
  dependencies: Dependencies;
  immutable: boolean;
};

// Use the pinned specification interpreter for declared JSON, text and bytes
// imports. One agent owns the whole graph, including dynamic imports.
export function resourceAssertions(item: ResourceCase) {
  const inputs = new Map(Object.entries(item.dependencies));
  inputs.set(item.id, item.source);
  const rejected = new Set<PromiseObject>();
  const uncaught: Value[] = [];
  const cache = new ModuleCache();
  const agent = new Agent({
    features: item.immutable ? ["immutable-arraybuffer"] : [],
    supportedImportAttributes: ["type"],
    uncaughtExceptionTrackers: new Set([
      (value) => {
        uncaught.push(value);
      }
    ]),
    hostHooks: {
      HostPromiseRejectionTrackers: new Set([
        (promise, operation) => {
          if (operation === "reject") {
            rejected.add(promise);
          } else {
            rejected.delete(promise);
          }
        }
      ]),
      HostLoadImportedModule(referrer, request, _host, payload) {
        const from = referrer.HostDefined?.specifier ?? item.id;
        const name = path.join(path.dirname(from), request.Specifier);
        const finish = (result: PlainCompletion<AbstractModuleRecord>) =>
          FinishLoadingImportedModule(referrer, request, payload, result);
        if (!/^\.\.?\//.test(request.Specifier) || !inputs.has(name)) {
          finish(Throw.TypeError("Unknown Test262 module"));
          return;
        }
        const key = cache.toCacheKey({
          Specifier: name,
          Attributes: request.Attributes
        });
        cache.load(
          key,
          (save) => {
            const leave = realm.pushTopContext();
            try {
              save(instantiate(name, inputs.get(name)!, request.Attributes[0]?.Value));
            } finally {
              leave?.();
            }
          },
          finish
        );
      }
    }
  });
  setSurroundingAgent(agent);
  const realm = new ManagedRealm({ specifier: item.id, resolverCache: cache });
  createTest262Intrinsics(realm, false);
  function instantiate(
    name: string,
    data: string | number[],
    type?: string
  ): PlainCompletion<AbstractModuleRecord> {
    if (type === undefined && typeof data === "string") {
      return realm.compileModule(data, { specifier: name });
    }
    const bytes = resourceBytes(data);
    if (type === "text") {
      return realm.createTextModule(new TextDecoder().decode(bytes));
    }
    if (type === "json" && name.endsWith(".json")) {
      return realm.createJSONModule(new TextDecoder().decode(bytes));
    }
    if (type === "bytes" && item.immutable) {
      // createBytesModule in the pinned engine allocates a mutable zeroed
      // buffer. Perform the immutable copy before creating the module record.
      const buffer = skipDebugger(
        AllocateImmutableArrayBuffer(
          realm.Intrinsics["%ArrayBuffer%"],
          bytes.length,
          new DataBlock(bytes),
          0,
          bytes.length
        )
      );
      if (buffer instanceof ThrowCompletion) {
        return buffer;
      }
      const value = ValueOfNormalCompletion(buffer);
      if (!IsImmutableBuffer(value)) {
        throw Error("Expected immutable module bytes");
      }
      return CreateBytesModule(value);
    }
    return Throw.TypeError("Incompatible Test262 import type");
  }
  function fail(value: Value): never {
    const leave = realm.pushTopContext();
    try {
      throw Error(inspect(value).split("\n")[0]);
    } finally {
      leave?.();
    }
  }
  function script(source: string) {
    const completion = realm.evaluateScriptSkipDebugger(source, {
      specifier: item.id
    });
    if (completion instanceof ThrowCompletion) {
      fail(completion.Value);
    }
    return ValueOfNormalCompletion(completion);
  }
  script(item.helpers);
  if (item.async) {
    script(`let __done = 0, __failed = false;
    function $DONE(error) { __done++; if (error !== undefined) __failed = true; }`);
  }
  if (item.module) {
    let result: ValueCompletion<PromiseObject> | undefined;
    realm.evaluateModule(item.source, item.id, (completion) => {
      result = completion;
    });
    agent.eventLoop.runOnce();
    if (!result) {
      throw Error("No module completion");
    }
    if (result instanceof ThrowCompletion) {
      fail(result.Value);
    }
    const promise = ValueOfNormalCompletion(result);
    if (promise.PromiseState === "rejected") {
      if (promise.PromiseResult === undefined) {
        throw Error("Missing module rejection reason");
      }
      fail(promise.PromiseResult);
    }
    if (promise.PromiseState !== "fulfilled") {
      throw Error("Pending module evaluation");
    }
  } else {
    script((item.strict ? '"use strict";\n' : "") + item.source);
  }
  agent.eventLoop.runOnce();
  if (uncaught.length) {
    fail(uncaught[0]);
  }
  if (agent.eventLoop.hasPendingJobs || rejected.size) {
    throw Error("Unfinished or rejected Test262 job");
  }
  if (item.async && script("__done===1 && !__failed") !== Value.true) {
    throw Error("Expected exactly one successful $DONE()");
  }
  const count = script("__checks");
  if (!(count instanceof NumberValue)) {
    throw Error("Invalid assertion count");
  }
  return R(count);
}
