/* Types that React Native's component properties are made of. Every property of a base is
 * the very declaration that the component has, so what a case shows of the component's
 * property holds for the base's. A property that fails there fails here too. */
const bases: Record<string, string[]> = {
  ViewProps: ["AccessibilityProps", "ViewPropsAndroid", "GestureResponderHandlers"],
  ImageProps: ["ImagePropsBase", "ImagePropsAndroid"],
  ScrollViewProps: ["ScrollViewPropsAndroid"],
  TextInputProps: ["TextInputAndroidProps"],
  RefreshControlProps: ["RefreshControlPropsAndroid"],
  ModalProps: ["ModalBaseProps", "ModalPropsAndroid"],
  // Text draws this very view, and here both names are one component.
  TextProps: ["unstable_NativeTextProps"]
};

/** The results that RESULTS also give for the bases among FEATURES. */
export function inherited<Row extends { id: string; feature: string }>(
  features: { id: string }[],
  results: Row[]
): Row[] {
  const known = new Set(features.map((feature) => feature.id));
  const measured = new Set(results.map((row) => row.feature));
  return results.flatMap((row) => {
    const [owner, property] = row.feature.split(".");
    return (bases[owner] ?? [])
      .map((base) => `${base}.${property}`)
      .filter((feature) => property && known.has(feature) && !measured.has(feature))
      .map((feature) => ({ ...row, id: `${row.id}: ${feature}`, feature }));
  });
}
