import path from "node:path";
import ts from "typescript";

/* What a type without members allows: the words of a union such as ReturnKeyTypeOptions.
 * aliases.json holds React Native's own answers; refresh.ts writes it. */
const root = path.resolve(import.meta.dirname, "../../..");
export const own = path.join(root, "modules/react/native.d.ts");

/** The words and basic types that each of NAMES in FILE is made of. */
export function aliases(file: string, names: string[]): Record<string, string[]> {
  const program = ts.createProgram([file], {
    skipLibCheck: true,
    strict: true,
    module: ts.ModuleKind.ESNext,
    moduleResolution: ts.ModuleResolutionKind.Bundler,
    customConditions: ["react-native-strict-api"]
  });
  const checker = program.getTypeChecker();
  const module = checker.getSymbolAtLocation(program.getSourceFile(file)!)!;
  const wanted = new Set(names);
  const found: Record<string, string[]> = {};
  for (const symbol of checker.getExportsOfModule(module)) {
    const real =
      symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol;
    if (!wanted.has(symbol.name) || !(real.flags & ts.SymbolFlags.TypeAlias)) {
      continue;
    }
    const type = checker.getDeclaredTypeOfSymbol(real);
    const basic =
      ts.TypeFlags.StringLike |
      ts.TypeFlags.NumberLike |
      ts.TypeFlags.BooleanLike |
      ts.TypeFlags.Undefined |
      ts.TypeFlags.Null;
    const parts = type.isUnion() ? type.types : [type];
    if (parts.every((part) => part.flags & basic)) {
      found[symbol.name] = parts.map((part) => checker.typeToString(part)).sort();
    }
  }
  return found;
}
