import type { Case } from "./case.ts";

/* Properties that React Native's own components take from a program and then replace, or
 * never pass on, on Android. The mounted page is the same with and without them. A name
 * for tests changes it, which shows that the comparison would see a difference. */
const child = "child";
export const replaced: Record<string, [string, any][]> = {
  Pressable: [["onClick", () => {}]],
  TextInput: [["onClick", () => {}]],
  ScrollView: [["experimental_endDraggingSensitivityMultiplier", 2]],
  ImageBackground: [
    ["width", 30],
    ["height", 40]
  ],
  RefreshControl: [["style", { marginTop: 9 }]],
  TouchableOpacity: [["screenReaderFocusable", true]],
  TouchableHighlight: [["screenReaderFocusable", true]],
  TouchableWithoutFeedback: [["screenReaderFocusable", true]],
  TouchableNativeFeedback: [
    ["screenReaderFocusable", true],
    ["style", { marginTop: 9 }]
  ]
};
/* Modal is no view. It hands on what it names itself and drops all that it has as one. */
const dropped = `
accessibilityActions accessibilityElementsHidden accessibilityHint
accessibilityIgnoresInvertColors accessibilityLabelledBy accessibilityLanguage
accessibilityLargeContentTitle accessibilityLiveRegion
accessibilityRespondsToUserInteraction accessibilityRole
accessibilityShowsLargeContentViewer accessibilityState accessibilityValue
accessibilityViewIsModal accessible aria-busy aria-checked aria-disabled aria-expanded
aria-hidden aria-labelledby aria-live aria-modal aria-selected aria-valuemax
aria-valuemin aria-valuenow aria-valuetext collapsable collapsableChildren
experimental_accessibilityOrder focusable hasTVPreferredFocus hitSlop id
importantForAccessibility nativeBackgroundAndroid nativeForegroundAndroid nativeID
needsOffscreenAlphaCompositing nextFocusDown nextFocusForward nextFocusLeft
nextFocusRight nextFocusUp onAccessibilityAction onAccessibilityEscape
onAccessibilityTap onBlur onBlurCapture onClick onClickCapture onFocus onFocusCapture
onGotPointerCapture onGotPointerCaptureCapture onKeyDown onKeyDownCapture onKeyUp
onKeyUpCapture onLayout onLostPointerCapture onLostPointerCaptureCapture onMagicTap
onMouseEnter onMouseLeave onMoveShouldSetResponder onMoveShouldSetResponderCapture
onPointerCancel onPointerCancelCapture onPointerDown onPointerDownCapture
onPointerEnter onPointerEnterCapture onPointerLeave onPointerLeaveCapture
onPointerMove onPointerMoveCapture onPointerOut onPointerOutCapture onPointerOver
onPointerOverCapture onPointerUp onPointerUpCapture onResponderEnd onResponderGrant
onResponderMove onResponderReject onResponderRelease onResponderStart
onResponderTerminate onResponderTerminationRequest onStartShouldSetResponder
onStartShouldSetResponderCapture onTouchCancel onTouchCancelCapture onTouchEnd
onTouchEndCapture onTouchMove onTouchMoveCapture onTouchStart onTouchStartCapture
pointerEvents removeClippedSubviews renderToHardwareTextureAndroid role
screenReaderFocusable shouldRasterizeIOS tabIndex`
  .trim()
  .split(/\s+/);

/* The exported component gives the reference of the program to these itself. */
export const references: Record<string, string> = {
  TouchableOpacity: "hostRef",
  TouchableHighlight: "hostRef",
  ScrollView: "scrollViewRef",
  Modal: "modalRef"
};

export type Shape = (element: any) => Promise<{ text: string; close: () => void }>;

export function replacedCases(R: any, create: any, shape: Shape): Case[] {
  const made = (name: string, props: any) => {
    const inner = create(R.View, { nativeID: child });
    if (name === "RefreshControl") {
      return create(R.ScrollView, {
        refreshControl: create(R.RefreshControl, { refreshing: false, ...props })
      });
    }
    if (name === "TextInput") {
      return create(R.TextInput, props);
    }
    if (name === "Modal") {
      return create(R.Modal, { visible: true, ...props }, inner);
    }
    const more = name === "ImageBackground" ? { source: { uri: "a.png" } } : {};
    return create(R[name], { ...more, ...props }, inner);
  };
  const seen = async (name: string, props: any) => {
    const { text, close } = await shape(made(name, props));
    close();
    return text;
  };
  return [
    ...Object.entries(replaced).flatMap(([name, rows]) =>
      rows.map(([property, value]) => ({
        id: `${name} replaces ${property}`,
        covers: [`${name}Props.${property}`],
        run: async () => {
          const plain = await seen(name, {});
          return [
            (await seen(name, { [property]: value })) === plain,
            (await seen(name, { accessibilityLabel: "other" })) === plain
          ];
        }
      }))
    ),
    ...dropped.map((property) => ({
      id: `Modal drops ${property}`,
      covers: [`ModalProps.${property}`],
      run: async () => {
        const value = property.startsWith("on") ? () => {} : true;
        const plain = await seen("Modal", {});
        return [
          (await seen("Modal", { [property]: value })) === plain,
          (await seen("Modal", { testID: "other" })) === plain
        ];
      }
    })),
    ...Object.entries(references).map(([name, property]) => ({
      id: `${name} replaces ${property}`,
      covers: [`${name}Props.${property}`],
      run: async () => {
        const own: any = { current: null },
          other: any = { current: null };
        const { close } = await shape(
          made(name, {
            ref: own,
            [property]: other
          })
        );
        const result = [own.current !== null, other.current !== null];
        close();
        return result;
      }
    }))
  ];
}
