import ts from "typescript";

/* Values to try a property with, where its type alone doesn't tell a useful one. */
const special: Record<string, string[]> = {
  source: ["{ uri: 'b.png' }"],
  src: ["'c.png'"],
  srcSet: ["'c.png 1x, d.png 2x'"],
  defaultSource: ["{ uri: 'd.png' }"],
  loadingIndicatorSource: ["{ uri: 'd.png' }"],
  colors: ["['red', 'blue']"],
  trackColor: ["{ false: 'red', true: 'blue' }"],
  accessibilityActions: ["[{ name: 'activate', label: 'a' }]"],
  keyExtractor: ["(item: any, i: number) => 'own' + i"],
  getItemLayout: ["(_: any, i: number) => ({ length: 9, offset: 9 * i, index: i })"],
  extraData: ["'other'"],
  initialScrollIndex: ["1"],
  numColumns: ["2"],
  stickyHeaderIndices: ["[0]"],
  snapToOffsets: ["[10, 40]"],
  contentOffset: ["{ x: 0, y: 5 }"],
  selection: ["{ start: 1, end: 2 }"],
  accessibilityState: ["{ disabled: true, selected: true, checked: true }"],
  accessibilityValue: ["{ min: 0, max: 9, now: 4 }"],
  viewabilityConfig: ["{ itemVisiblePercentThreshold: 10 }"],
  maintainVisibleContentPosition: ["{ minIndexForVisible: 0 }"],
  background: ["{ type: 'RippleAndroid', color: 'red', borderless: false }"],
  viewabilityConfigCallbackPairs: [
    "[{ viewabilityConfig: { itemVisiblePercentThreshold: 10 }, onViewableItemsChanged: told }]"
  ],
  experimental_accessibilityOrder: ["['child']"],
  experimental_acceptDragAndDropTypes: ["['text/plain']"],
  nativeBackgroundAndroid: [
    "{ type: 'RippleAndroid', color: 'red', borderless: false }"
  ],
  nativeForegroundAndroid: [
    "{ type: 'RippleAndroid', color: 'red', borderless: false }"
  ],
  refreshControl: ["child('refresh')"],
  data: ["[4, 5]"],
  sections: ["[{ title: 'b', data: [4] }]"],
  android_ripple: ["{ color: 'red' }"]
};

function samples(checker: ts.TypeChecker, name: string, type: ts.Type): string[] {
  if (special[name]) {
    return special[name];
  }
  if (/Ref$/.test(name)) {
    return ["told"];
  }
  if (/^style$|Style$/.test(name)) {
    return ["{ opacity: 0.5 }"];
  }
  const found = new Set<string>();
  const color = /olor/.test(name);
  for (const part of type.isUnion() ? type.types : [type]) {
    const { flags } = part;
    if (flags & (ts.TypeFlags.Undefined | ts.TypeFlags.Null | ts.TypeFlags.Void)) {
      continue;
    } else if (part.isStringLiteral()) {
      found.add(JSON.stringify(part.value));
    } else if (part.isNumberLiteral()) {
      found.add(String(part.value));
    } else if (flags & ts.TypeFlags.BooleanLike) {
      found.add("true");
      found.add("false");
    } else if (flags & ts.TypeFlags.Number) {
      found.add("3");
    } else if (color || flags & ts.TypeFlags.String) {
      found.add(color ? "'red'" : "'sample'");
    } else if (/Component$|^render/.test(name)) {
      found.add("() => child('other')");
    } else if (/^on[A-Z]/.test(name) || part.getCallSignatures().length) {
      found.add("told");
    } else if (/nset|slop|offset/i.test(name)) {
      found.add("{ top: 9, left: 9, right: 9, bottom: 9 }");
    }
  }
  return [...found];
}

/** Each component's properties on Android, with the values to try them with. */
export function declared(types: string) {
  const program = ts.createProgram([types], {
    skipLibCheck: true,
    strict: true,
    module: ts.ModuleKind.ESNext,
    moduleResolution: ts.ModuleResolutionKind.Bundler,
    customConditions: ["react-native-strict-api"]
  });
  const checker = program.getTypeChecker();
  const module = checker.getSymbolAtLocation(program.getSourceFile(types)!)!;
  const exported = checker.getExportsOfModule(module);
  const values = new Set(exported.map((symbol) => symbol.name));
  const result: Record<string, Record<string, string[]>> = {};
  for (const symbol of exported) {
    const name = symbol.name.replace(/Props$/, "");
    if (name === symbol.name || !values.has(name)) {
      continue;
    }
    const alias = symbol.flags & ts.SymbolFlags.Alias;
    const real = alias ? checker.getAliasedSymbol(symbol) : symbol;
    const type = checker.getDeclaredTypeOfSymbol(real);
    const found = new Map<string, string[]>();
    for (const part of type.isUnion() ? type.types : [type]) {
      for (const property of checker.getPropertiesOfType(part)) {
        const platforms = property
          .getJsDocTags(checker)
          .filter((tag) => tag.name === "platform")
          .map((tag) => ts.displayPartsToString(tag.text));
        const other = platforms.length && !platforms.some((one) => /android/.test(one));
        if (!other && !["key", "ref", "children"].includes(property.name)) {
          const kind = checker.getTypeOfSymbol(property);
          found.set(property.name, samples(checker, property.name, kind));
        }
      }
    }
    result[name] = Object.fromEntries([...found].sort(([a], [b]) => (a < b ? -1 : 1)));
  }
  return result;
}
