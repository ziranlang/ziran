import ts from "typescript";
import { idleProperties, unsent, unsentEvents } from "./idle.ts";

/* The types mark these for iOS, but the Kotlin code of the pinned version has them too. */
const onAndroid = new Set(
  (
    "defaultSource direction flashScrollIndicators hasTVPreferredFocus " +
    "isGrayscaleEnabled isInvertColorsEnabled minimumFontScale onProgress shadowColor"
  ).split(" ")
);

/* What React Native has only on iOS: names with IOS in them, and what its types mark for
 * iOS without Android. Ziran follows Android, so the inventory leaves them out. */
export function unused(types: string, ids: string[]): Map<string, string> {
  const program = ts.createProgram([types], {
    skipLibCheck: true,
    strict: true,
    module: ts.ModuleKind.ESNext,
    moduleResolution: ts.ModuleResolutionKind.Bundler,
    customConditions: ["react-native-strict-api"]
  });
  const checker = program.getTypeChecker();
  const module = checker.getSymbolAtLocation(program.getSourceFile(types)!)!;
  const exported = new Map(
    checker
      .getExportsOfModule(module)
      .map((symbol) => [
        symbol.name,
        symbol.flags & ts.SymbolFlags.Alias ? checker.getAliasedSymbol(symbol) : symbol
      ])
  );
  /** Whether SYMBOL is for iOS alone. A shared one can be declared more than once. */
  const apple = (symbol: ts.Symbol) => {
    const platforms = symbol
      .getJsDocTags(checker)
      .filter((tag) => tag.name === "platform")
      .map((tag) => ts.displayPartsToString(tag.text));
    return (
      platforms.some((name) => /\bios\b/.test(name)) &&
      !platforms.some((name) => /android/.test(name))
    );
  };
  const found = new Map<string, string>();
  const idle = new Set(
    idleProperties.map(([name, property]) => `${name}Props.${property}`)
  );
  for (const id of ids) {
    const [owner, member] = id.split(".");
    if (unsentEvents.has(owner) || unsent.has(member)) {
      found.set(id, "React Native doesn't send it on Android");
      continue;
    } else if (idle.has(id)) {
      found.set(id, "It has no effect in React Native on Android");
      continue;
    }
    if (owner.startsWith("InputAccessoryView")) {
      found.set(id, "React Native only warns about it on Android");
      continue;
    } else if (/IOS/.test(owner)) {
      found.set(id, "Its name in React Native says that it is for iOS alone");
      continue;
    }
    const symbol = exported.get(owner);
    if (!member || !symbol || onAndroid.has(member)) {
      continue;
    }
    const type =
      symbol.flags & ts.SymbolFlags.Type
        ? checker.getDeclaredTypeOfSymbol(symbol)
        : checker.getTypeOfSymbol(symbol);
    const properties = (type.isUnion() ? type.types : [type])
      .map((part) => checker.getPropertyOfType(part, member))
      .filter((property) => property !== undefined);
    if (/IOS$/.test(member)) {
      found.set(id, "Its name in React Native says that it is for iOS alone");
    } else if (properties.length && properties.every(apple)) {
      found.set(id, "React Native's types mark it for iOS alone");
    }
  }
  return found;
}
