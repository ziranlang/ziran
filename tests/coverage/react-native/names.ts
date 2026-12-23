import fs from "node:fs";
import path from "node:path";
import ts from "typescript";

/* A program can only import from React Native here what it can import from the real one.
 *
 * names.json holds the names that React Native's own types export; refresh.ts writes it. */
const here = import.meta.dirname;
const root = path.resolve(here, "../../..");

/* Names of ours that are still there. This list only gets shorter. */
const ours = new Set([
  // The window of an app calls it, because the host doesn't draw the component itself yet.
  "renderApplication",
  // The other sources of the module use them.
  "react_android_sync",
  "react_resource",
  // The compiler reads them for JSX.
  "IgnoredView",
  "JSXIgnored",
  "JSXRoot",
  // An image has no mark yet for types that only its own declarations use.
  ..."AlertStatic AnimatedAPI AnimatedEndResult AnimatedNativeConfig".split(" "),
  ..."AnimatedParallelConfig AnimatedPoint AnimatedValueClass".split(" "),
  ..."AnimatedValueState AnimatedValueXYClass AppParameters AppRegistryStatic".split(
    " "
  ),
  ..."BackHandlerAPI BackResult BackSubscription BlobData DOMRectReadOnly".split(" "),
  ..."DeviceEventEmitterStatic DimensionSizes DimensionsAPI EasingStatic".split(" "),
  ..."FlatListHandle ItemLayout LayoutAnimationStatic ListBase ListProps".split(" "),
  ..."NativeMethods NativeModuleRegistry NetworkPart PlatformStatic PressProps".split(
    " "
  ),
  ..."PressableStyle PushNotificationIOSStatic RippleBackground ScrollHandler".split(
    " "
  ),
  ..."Section StyleRecord StyleSheetStatic TouchableProps TransformItem".split(" "),
  ..."UIManagerStatic ViewBase ViewManagerConfig ViewToken".split(" ")
]);

/** The names that a file of declarations exports. */
export function exported(file: string): string[] {
  const source = ts.createSourceFile(
    file,
    fs.readFileSync(file, "utf8"),
    ts.ScriptTarget.Latest
  );
  const names = new Set<string>();
  for (const part of source.statements) {
    if (ts.isExportDeclaration(part)) {
      const clause = part.exportClause;
      if (!clause) {
        const from = (part.moduleSpecifier as ts.StringLiteral).text;
        exported(path.join(path.dirname(file), from + ".d.ts")).forEach((name) =>
          names.add(name)
        );
        continue;
      }
      const parts = ts.isNamespaceExport(clause) ? [clause] : clause.elements;
      parts.forEach((item) => names.add(item.name.text));
    } else if (
      ts.canHaveModifiers(part) &&
      ts.getModifiers(part)?.some((word) => word.kind === ts.SyntaxKind.ExportKeyword)
    ) {
      const parts = ts.isVariableStatement(part)
        ? part.declarationList.declarations
        : [part as unknown as ts.NamedDeclaration];
      parts.forEach((item) => names.add((item.name as ts.Identifier).text));
    }
  }
  return [...names].sort();
}

if (import.meta.main) {
  const real = new Set(
    JSON.parse(fs.readFileSync(path.join(here, "names.json"), "utf8"))
  );
  /* zx_view_AppRegistry is for the compiler: it opens the window of an index.js. */
  const mine = exported(path.join(root, "modules/react/native.d.ts")).filter(
    (name) => !name.startsWith("zx_view_")
  );
  const extra = mine.filter((name) => !real.has(name));
  const added = extra.filter((name) => !ours.has(name));
  const gone = [...ours].filter((name) => !extra.includes(name));
  if (added.length) {
    console.error(`React Native does not export ${added.join(", ")}`);
    process.exitCode = 1;
  }
  if (gone.length) {
    console.error(`Take ${gone.join(", ")} out of the list "ours"`);
    process.exitCode = 1;
  }
  if (!process.exitCode) {
    const same = mine.length - extra.length;
    console.log(
      `PASS ${same} of ${real.size} names as in React Native, ${extra.length} ours`
    );
  }
}
