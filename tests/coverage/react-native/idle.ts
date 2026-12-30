/* What React Native's types offer on every system and its Android version never uses.
 * reference/idle.ts proves each of these when the answers are recorded: the Android views
 * are the same with and without the property, apart from names that no Android code reads,
 * and no touch or focus reaches a handler. */

/* Android sends none of these. Keys need `enableKeyEvents`, which is off in this version,
 * and Pressability has no hovering on Android. */
export const unsent = new Set(
  (
    "onAccessibilityTap onAccessibilityEscape onMagicTap onMouseEnter onMouseLeave " +
    "onGotPointerCapture onGotPointerCaptureCapture onLostPointerCapture " +
    "onLostPointerCaptureCapture onKeyDown onKeyDownCapture onKeyUp onKeyUpCapture " +
    "onHoverIn onHoverOut delayHoverIn delayHoverOut rejectResponderTermination"
  ).split(" ")
);
/* The events that only those handlers get. */
export const unsentEvents = new Set(
  "MouseEvent NativeMouseEvent KeyDownEvent KeyUpEvent KeyEvent".split(" ")
);

const states = "aria-busy aria-checked aria-disabled aria-expanded aria-selected";
const values = "aria-valuemax aria-valuemin aria-valuenow aria-valuetext";
const aria = `${states} ${values} aria-hidden aria-label aria-labelledby aria-live`;
const focus = "onBlur onFocus";
const named = "accessibilityLabelledBy aria-labelledby role";
const press =
  "onResponderGrant onResponderMove onResponderRelease onResponderTerminate " +
  "onResponderTerminationRequest onStartShouldSetResponder";
const own = "onResponderTerminationRequest onStartShouldSetResponder";

const idle: Record<string, string> = {
  ActivityIndicator: aria,
  DrawerLayoutAndroid: aria,
  FlatList: "strictMode",
  Image: `aria-live ${values}`,
  ImageBackground: `aria-live ${values}`,
  Modal: "accessibilityLabel aria-label",
  Pressable: press,
  ProgressBarAndroid: aria,
  RefreshControl: aria,
  ScrollView: `${aria} ${own} onResponderReject onStartShouldSetResponderCapture`,
  Switch: `${aria} ${own} onTintColor thumbTintColor tintColor`,
  Text: `aria-labelledby aria-live ${values}`,
  TextInput: `aria-live ${values} forwardedRef importantForAccessibility ${press}`,
  TouchableHighlight: `${states} ${focus} ${named}`,
  TouchableNativeFeedback: `${focus} ${named}`,
  TouchableOpacity: `${focus} ${named}`,
  TouchableWithoutFeedback: `aria-label ${named} style`,
  unstable_NativeText: `${aria} isHighlighted isPressable onAccessibilityAction onLongPress onPress onPressIn onPressOut pressRetentionOffset`
};

/** The properties of each component without an effect on Android. */
export const idleProperties: [component: string, property: string][] = Object.entries(
  idle
).flatMap(([name, text]) =>
  text.split(" ").map((property): [string, string] => [name, property])
);

/* A view without children is only asked for a touch that nobody has yet, and Switch and
 * TextInput take every touch from its start. So no touch ever calls these. */
const refused = "onResponderReject";
const claims = `${refused} onMoveShouldSetResponder onMoveShouldSetResponderCapture`;
export const unasked: [component: string, properties: string[]][] = [
  ["ActivityIndicator", [refused]],
  ["Image", [refused]],
  ["ImageBackground", [refused]],
  ["ProgressBarAndroid", [refused]],
  ["Switch", claims.split(" ")],
  ["TextInput", claims.split(" ")]
];

/* Android's views for these are no ViewGroup, so a child of theirs is an error there.
 * refresh.ts looks at the Kotlin classes. */
export const childless: Record<string, string> = {
  ActivityIndicator: "progressbar/ReactProgressBarViewManager.kt",
  ProgressBarAndroid: "progressbar/ReactProgressBarViewManager.kt",
  Switch: "switchview/ReactSwitchManager.kt"
};

/* A ripple shows once a view gets the command `setPressed`, which only Pressable with
 * `android_ripple` and TouchableNativeFeedback send, each for its own ripple. */
export const undrawn = ["nativeBackgroundAndroid", "nativeForegroundAndroid"];

/* Kotlin sources of React Native, and what each says about a property without an effect. */
export const dormant: [property: string, file: string, says: RegExp][] = [
  [
    "experimental_accessibilityOrder",
    "internal/featureflags/ReactNativeFeatureFlagsDefaults.kt",
    /fun enableAccessibilityOrder\(\): Boolean = false/
  ],
  [
    "statusBarBackgroundColor",
    "views/drawer/ReactDrawerLayoutManager.kt",
    /fun setStatusBarBackgroundColor\([^)]*\): Unit = Unit/
  ],
  // It fills the corners that a picture's own rounding leaves, which is always 0.
  [
    "overlayColor",
    "views/image/ReactImageView.kt",
    /RoundingParams\.fromCornersRadius\(0f\)/
  ]
];
/* No function of the public types gives or takes these. refresh.ts looks through them. */
export const unreachable = ["PublicRootInstance"];
/* Only a plain view has a back. No other Kotlin file than this one has the word. */
export const backed = "views/view/ReactViewManager.kt";
export const backless = ["TextStyle", "ImageStyle"].map(
  (name) => `${name}.backfaceVisibility`
);

/* These only report that they do nothing, which reference/idle.ts proves, too. */
export const reports = [
  "AppRegistry.unmountApplicationComponentAtRootTag",
  "LayoutAnimation.checkConfig",
  "UIManager.setLayoutAnimationEnabledExperimental"
];
/* No code of the Android host has these words. refresh.ts looks through all of it. */
export const unfilled = [
  "NativeScrollEvent.zoomScale",
  "NativePointerEvent.relatedTarget"
];
/* React Native 0.88 has nothing behind these on Android: the first only reports that,
 * the second fails there. reference/idle.ts proves both. */
export const hollow = [
  "UIManager.getViewManagerConfig",
  "AccessibilityInfo.setAccessibilityFocus"
];

/* The old architecture had these. Now they say that they are gone. */
export const gone =
  "createView updateView setChildren manageChildren setJSResponder clearJSResponder".split(
    " "
  );
