import vm from "node:vm";

// Load only the files belonging to this pinned Test262 graph. Each invocation
// has a fresh realm and a single instance of each module, including cycles.
export async function runGraph(
  context: vm.Context,
  id: string,
  source: string,
  module: boolean,
  dependencies: Record<string, string>,
  expectedError?: string
) {
  const url = (name: string) => new URL(name, "file:///").href;
  const entry = url(id);
  const sources = new Map(
    Object.entries(dependencies).map(([name, text]) => [url(name), text])
  );
  if (module) {
    sources.set(entry, source);
  }
  const modules = new Map<string, vm.SourceTextModule>();
  const evaluations = new Map<string, Promise<vm.SourceTextModule>>();
  let loadingFailed = false;
  const TypeErrorInRealm = vm.runInContext("TypeError", context);
  function resolve(specifier: string, referrer: string) {
    if (!/^\.\.?\//.test(specifier)) {
      loadingFailed = true;
      throw new TypeErrorInRealm("Expected a relative module specifier");
    }
    return new URL(specifier, referrer).href;
  }
  function load(identifier: string): vm.SourceTextModule {
    const cached = modules.get(identifier);
    if (cached) {
      return cached;
    }
    const text = sources.get(identifier);
    if (text === undefined) {
      throw new TypeErrorInRealm(`Missing Test262 module ${identifier}`);
    }
    const record = new vm.SourceTextModule(text, {
      context,
      identifier,
      initializeImportMeta(meta) {
        meta.url = identifier;
      },
      importModuleDynamically(specifier) {
        return evaluate(resolve(specifier, identifier));
      }
    });
    modules.set(identifier, record);
    return record;
  }
  async function start(identifier: string) {
    let record: vm.SourceTextModule;
    try {
      record = load(identifier);
      if (record.status === "unlinked") {
        await record.link((specifier, parent) =>
          load(resolve(specifier, parent.identifier))
        );
      }
    } catch (error) {
      // A dynamic dependency can fail to load while its parent evaluates.
      // That TypeError is not the rejection under test.
      loadingFailed = true;
      throw error;
    }
    if (expectedError && identifier === entry) {
      try {
        await record.evaluate({ timeout: 1500 });
      } catch (error) {
        if (loadingFailed || record.status !== "errored" || record.error !== error) {
          throw error;
        }
        const check = vm.runInContext("assert.throws", context);
        check(context[expectedError], () => {
          throw error;
        });
        return record;
      }
      throw Error("Test262 module evaluation completed without an exception");
    }
    await record.evaluate({ timeout: 1500 });
    return record;
  }
  function evaluate(identifier: string): Promise<vm.SourceTextModule> {
    if (!evaluations.has(identifier)) {
      evaluations.set(identifier, start(identifier));
    }
    return evaluations.get(identifier)!;
  }
  if (module) {
    await evaluate(entry);
  } else {
    new vm.Script(source, {
      filename: id,
      importModuleDynamically(specifier) {
        return evaluate(resolve(specifier, entry));
      }
    }).runInContext(context, { timeout: 1500 });
  }
}
