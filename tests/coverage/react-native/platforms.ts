import ts from "typescript";
import {
  backless,
  childless,
  dormant,
  gone,
  hollow,
  idleProperties,
  reports,
  unasked,
  unfilled,
  undrawn,
  unreachable,
  unsent,
  unsentEvents
} from "./idle.ts";

/* The types mark these for iOS, but the Kotlin code of the pinned version has them too. */
const onAndroid = new Set(
  (
    "defaultSource direction flashScrollIndicators hasTVPreferredFocus " +
    "isGrayscaleEnabled isInvertColorsEnabled minimumFontScale onProgress shadowColor"
  ).split(" ")
);

/* What React Native has only on iOS: names with IOS in them, and what its types mark for
 * iOS without Android. Ziran follows Android, so the inventory leaves them out. */
const words = (text: string) => new Set(text.split(" "));
/* Methods that a component's class has because React calls them, and its own state. */
const lifecycle = words(
  "UNSAFE_componentWillMount UNSAFE_componentWillReceiveProps componentDidMount " +
    "componentDidUpdate componentWillUnmount render state viewRef"
);
/* Without `enableImperativeFocus`, which is off in this version, only a text field takes
 * the focus this way. reference/idle.ts proves it. */
const focusing = words("blur focus");
/* What only the iOS branch of a shared module reads, although the types don't say so. */
const appleOnly = words(
  "ShareOptions.subject ShareOptions.excludedActivityTypes ShareOptions.tintColor " +
    "ShareOptions.anchor ShareContent.url AlertButton.isPreferred " +
    "AlertOptions.userInterfaceStyle DeviceInfoConstants.isIPhoneX_deprecated " +
    "UIManager.focus UIManager.blur UIManager.lazilyLoadView"
);
const appleTypes = words(
  "ShareActionSheetError PushNotificationPermissions EdgeInsetsProp EdgeInsetsValue"
);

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
    idleProperties.flatMap(([name, property]) => [
      `${name}Props.${property}`,
      ...(name === "Image" ? [`ImagePropsBase.${property}`] : [])
    ])
  );
  const never = new Set(
    unasked.flatMap(([name, properties]) =>
      properties.flatMap((property) => [
        `${name}Props.${property}`,
        ...(name === "Image" ? [`ImagePropsBase.${property}`] : [])
      ])
    )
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
    if (member === "children" && childless[owner.replace(/Props$/, "")]) {
      found.set(id, "Its view on Android takes no children");
      continue;
    }
    if (undrawn.includes(member)) {
      found.set(id, "Only a private command of React Native's own controls shows it");
      continue;
    }
    if (dormant.some(([property]) => property === member)) {
      found.set(id, "It has no effect in React Native on Android");
      continue;
    }
    if (unreachable.includes(id)) {
      found.set(id, "Nothing that a program can call gives or takes it");
      continue;
    }
    if (backless.includes(id)) {
      found.set(id, "Only a plain view has a back in React Native on Android");
      continue;
    }
    if (never.has(id)) {
      found.set(id, "No touch ever calls it in React Native");
      continue;
    }
    if (appleTypes.has(owner) || appleOnly.has(id)) {
      found.set(id, "Only the iOS part of React Native uses it");
      continue;
    } else if (
      lifecycle.has(member) &&
      (owner.endsWith("Instance") || ids.includes(`${owner}Instance`))
    ) {
      found.set(id, "React calls it itself, never a program");
      continue;
    } else if (
      focusing.has(member) &&
      /Instance$|^DrawerLayoutAndroid$/.test(owner) &&
      owner !== "TextInputInstance" &&
      owner !== "HostInstance"
    ) {
      found.set(id, "It has no effect in React Native on Android");
      continue;
    } else if (owner === "UIManager" && gone.includes(member)) {
      found.set(id, "It only reports that the new architecture has no such method");
      continue;
    }
    if (unfilled.includes(id)) {
      found.set(id, "React Native doesn't send it on Android");
      continue;
    } else if (hollow.includes(id)) {
      found.set(id, "React Native 0.88 can't do it on Android");
      continue;
    }
    if (reports.includes(id)) {
      found.set(id, "It only reports that it does nothing");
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
