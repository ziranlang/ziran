/* Types that only name the shape of a value which a program hands over or gets: a function
 * or a record without members of its own in the list. Such a type passes once every place
 * that takes or gives the value passes. */
export const witnesses: Record<string, string[]> = {
  ColorValue: ["processColor", "ViewStyle.backgroundColor"],
  ComponentProvider: ["AppRegistry.registerComponent", "AppRegistry.registerSection"],
  EasingFunction: ["Easing.linear", "Easing.bezier", "Easing.in", "Easing.out"],
  HostComponent: ["unstable_NativeView"],
  Pressable: ["PressableProps.onPress", "PressableProps.children"],
  RefreshControl: ["RefreshControlProps.refreshing", "RefreshControlProps.onRefresh"],
  TouchableWithoutFeedback: ["TouchableWithoutFeedbackProps.onPress"],
  FilterFunction: ["ViewStyle.filter"],
  IgnorePattern: ["LogBox.ignoreLogs"],
  ListViewToken: ["SectionListProps.onViewableItemsChanged"],
  Separators: ["SectionListProps.ItemSeparatorComponent"],
  ImageSource: ["ImageProps.source"],
  ImageSourcePropType: ["ImageProps.source"],
  LayoutAnimationProperties: ["LayoutAnimation.Properties"],
  LayoutAnimationTypes: ["LayoutAnimation.Types"],
  ListRenderItem: ["FlatListProps.renderItem"],
  ListRenderItemInfo: ["FlatListProps.renderItem"],
  MeasureInWindowOnSuccessCallback: ["HostInstance.measureInWindow"],
  MeasureLayoutOnSuccessCallback: ["HostInstance.measureLayout"],
  MeasureOnSuccessCallback: ["HostInstance.measure"],
  PlatformSelectSpec: ["Platform.select"],
  ProcessedColorValue: ["processColor"],
  RootTag: ["AppRegistry.runApplication"],
  Runnable: ["AppRegistry.registerRunnable", "AppRegistry.getRunnable"],
  Runnables: ["AppRegistry.getSections", "AppRegistry.getRegistry"],
  ScrollToLocationParamsType: ["SectionListInstance.scrollToLocation"],
  SectionBase: ["SectionListProps.sections"],
  SectionListData: ["SectionListProps.sections"],
  SectionListRenderItem: ["SectionListProps.renderItem"],
  StyleProp: ["ViewProps.style", "TextProps.style"],
  "PointValue.x": ["Animated.ValueXY"],
  "PointValue.y": ["Animated.ValueXY"],
  "TransformsStyle.transform": ["ViewStyle.transform"],
  "TransformsStyle.transformOrigin": ["ViewStyle.transformOrigin"],
  TaskProvider: [
    "AppRegistry.registerHeadlessTask",
    "AppRegistry.registerCancellableHeadlessTask"
  ]
};

/** The types among FEATURES that RESULTS witness. */
export function witnessed(
  features: { id: string }[],
  results: { feature: string; status: "pass" | "fail" }[]
) {
  const known = new Set(features.map((feature) => feature.id));
  const failed = new Set(
    results.filter((row) => row.status === "fail").map((row) => row.feature)
  );
  const measured = new Set(results.map((row) => row.feature));
  return Object.entries(witnesses)
    .filter(
      ([type, places]) =>
        known.has(type) &&
        !measured.has(type) &&
        places.every((place) => measured.has(place))
    )
    .map(([type, places]) => {
      const wrong = places.filter((place) => failed.has(place)),
        status = wrong.length ? ("fail" as const) : ("pass" as const);
      return {
        id: `${type}: its values`,
        feature: type,
        expected: ["every place matches"],
        actual: [wrong.length ? `${wrong.join(", ")} differ` : "every place matches"],
        status,
        backends: { native: status }
      };
    });
}
