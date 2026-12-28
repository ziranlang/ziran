import path from "node:path/posix";
import vm from "node:vm";
import { resourceBytes, type Dependencies } from "./resource-files.ts";

export type Graph = { id: string; source: string; dependencies: Dependencies };
export type ResolutionError =
  { binding: string } | { dependency: string } | { json: string; offset: number };

// Keep entry parsing, dependency loading, linking and evaluation distinct.
// In particular, an early error in the entry cannot satisfy a linking test.
export async function resolveModule({
  id,
  source,
  dependencies
}: Graph): Promise<ResolutionError> {
  const context = vm.createContext({});
  const realmSyntax = vm.runInContext("SyntaxError", context);
  const syntax = (error: unknown): error is SyntaxError =>
    error instanceof SyntaxError || error instanceof realmSyntax;
  const main = new vm.SourceTextModule(source, { context, identifier: id });
  const modules = new Map<string, vm.Module>([[id, main]]);
  function target(parent: string, specifier: string) {
    if (!/^\.\.?\//.test(specifier)) {
      throw Error("Expected a relative module specifier");
    }
    return path.join(path.dirname(parent), specifier);
  }
  // Load in source order, depth first. Concurrent linker callbacks can report
  // a later sibling's error before a nested dependency has been parsed.
  function load(unit: vm.SourceTextModule): ResolutionError | undefined {
    for (const request of unit.moduleRequests) {
      const name = target(unit.identifier, request.specifier);
      const data = name === id ? source : dependencies[name];
      if (data === undefined) {
        throw Error(`Missing module ${name}`);
      }
      if (
        typeof data === "string"
          ? request.attributes.type !== undefined
          : request.attributes.type !== "json" || !name.endsWith(".json")
      ) {
        throw Error("Unsupported module type");
      }
      if (modules.has(name)) {
        continue;
      }
      if (typeof data !== "string") {
        let value: unknown;
        try {
          value = JSON.parse(
            new TextDecoder("utf-8", { fatal: true }).decode(resourceBytes(data))
          );
        } catch (error) {
          const offset = syntax(error) && /position (\d+)/.exec(error.message);
          if (!offset) {
            throw error;
          }
          return { json: name, offset: Number(offset[1]) };
        }
        modules.set(
          name,
          new vm.SyntheticModule(
            ["default"],
            function () {
              this.setExport("default", value);
            },
            { context, identifier: name }
          )
        );
        continue;
      }
      let dependency: vm.SourceTextModule;
      try {
        dependency = new vm.SourceTextModule(data, { context, identifier: name });
      } catch (error) {
        if (!syntax(error)) {
          throw error;
        }
        return { dependency: name };
      }
      modules.set(name, dependency);
      const failed = load(dependency);
      if (failed) {
        return failed;
      }
    }
  }
  const failed = load(main);
  if (failed) {
    return failed;
  }
  try {
    await main.link((specifier, parent) =>
      modules.get(target(parent.identifier, specifier))!
    );
  } catch (error) {
    if (!syntax(error)) {
      throw error;
    }
    const name =
      /(?:does not provide an export named|contains conflicting star exports for name|Detected cycle while resolving name) '([$\w]+)'/.exec(
        error.message
      );
    if (!name) {
      throw error;
    }
    return { binding: name[1] };
  }
  throw Error("Reference linked a negative module without a SyntaxError");
}
