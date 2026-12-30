import type { Controls, Facts } from "../controls.ts";
import { all, nodes, show } from "./lists.ts";

declare const require: (name: string) => any;
const { createElement } = require("react");
type Node = { family: { name: string }; props: any; children: Node[] };

const color = (value: any) => (value == null ? undefined : value >>> 0);
const find = (page: Node[], name: string) =>
  page.find((node) => node.family.name === name)!;
const words = (page: Node[]) =>
  page
    .filter((node) => node.family.name === "RCTRawText")
    .map((node) => node.props.text)
    .join("");

// Android's names in a form filler, and those of the web.
const completions: Record<string, string> = {
  password: "current-password",
  "password-new": "new-password",
  "sms-otp": "one-time-code",
  "name-given": "given-name",
  "name-middle": "additional-name",
  "name-family": "family-name",
  "name-prefix": "honorific-prefix",
  "name-suffix": "honorific-suffix",
  "birthdate-full": "bday",
  "birthdate-day": "bday-day",
  "birthdate-month": "bday-month",
  "birthdate-year": "bday-year",
  gender: "sex",
  "postal-address-region": "address-line1",
  "postal-address-locality": "address-line2",
  "postal-address-country": "country"
};
// Android's keyboards, and the input modes of the web with the same keys.
const keyboards: Record<string, string> = {
  "number-pad": "numeric",
  "decimal-pad": "decimal",
  numeric: "decimal",
  "phone-pad": "tel",
  "email-address": "email",
  url: "url"
};
const places: Record<string, string> = {
  top: "start",
  center: "center",
  bottom: "end"
};

/* TextAttributeProps.kt: how large a text is for a reader who wants all twice as large. */
const scaled = ({ fontSize, allowFontScaling, maxFontSizeMultiplier: most }: any) =>
  fontSize * (allowFontScaling === false ? 1 : most >= 1 ? Math.min(2, most) : 2);

/* What ReactProgressBarViewManager.kt does with these. */
const spinner = (page: Node[]): Facts => {
  const { props } = find(page, "AndroidProgressBar");
  return {
    shown: props.animating !== false,
    turns: props.animating !== false && props.indeterminate !== false,
    line: props.styleAttr === "Horizontal",
    size: props.width,
    color: color(props.color)
  };
};

const picture = (page: Node[]): Facts => ({
  tint: color(find(page, "RCTImageView").props.tintColor),
  blur: find(page, "RCTImageView").props.blurRadius ?? 0
});

const readers: Record<string, (page: Node[]) => Facts> = {
  TextInput: (page) => {
    const { props } = find(page, "AndroidTextInput");
    return {
      text: written ?? props.text ?? words(all(find(page, "AndroidTextInput"))),
      placeholder: props.placeholder,
      placeholderColor: color(props.placeholderTextColor),
      editable: props.editable !== false,
      longest: props.maxLength,
      multiline: props.multiline === true,
      lines: props.numberOfLines,
      capitals: props.autoCapitalize,
      correct: props.autoCorrect == null ? undefined : props.autoCorrect ? "on" : "off",
      complete: completions[props.autoComplete] ?? props.autoComplete ?? undefined,
      focus: props.autoFocus === true,
      caretHidden: props.caretHidden === true,
      caret: color(props.cursorColor),
      // A field of one line offers "done" without a wish.
      key: props.returnKeyType === "default" ? "done" : props.returnKeyType,
      keyboard:
        props.showSoftInputOnFocus === false
          ? "none"
          : (keyboards[props.keyboardType] ?? "text"),
      secret: props.secureTextEntry === true,
      // Whether Enter also takes the focus away shows only in a window.
      submits: props.submitBehavior !== "newline",
      selects: props.selectTextOnFocus === true,
      chosen: chosen ?? undefined,
      scaled: scaled(props),
      menu: props.contextMenuHidden !== true,
      whole: props.disableFullscreenUI !== true,
      fills: props.importantForAutofill ?? "auto",
      drops: props.acceptDragAndDropTypes,
      label: props.returnKeyLabel,
      handle: color(props.selectionHandleColor),
      align: props.textAlign,
      place: places[props.textAlignVertical]
    };
  },
  Switch: (page) => {
    const { props } = find(page, "AndroidSwitch");
    return {
      on: props.on,
      editable: props.enabled !== false,
      track: color(props.trackTintColor),
      thumb: color(props.thumbTintColor)
    };
  },
  Button: (page) => {
    const { props } = find(page, "RCTView"),
      text = find(page, "RCTText").props;
    return {
      title: words(page),
      ground: color(props.backgroundColor),
      color: color(text.color),
      state: Object.fromEntries(
        Object.entries(props.accessibilityState ?? {}).filter(([, on]) => on != null)
      ),
      label: props.accessibilityLabel,
      hint: props.accessibilityHint,
      grouped: props.accessible !== false,
      actions: props.accessibilityActions,
      hidden: props.importantForAccessibility === "no-hide-descendants",
      test: props.testID
    };
  },
  ActivityIndicator: spinner,
  ProgressBarAndroid: spinner,
  RefreshControl: (page) => {
    const { props } = find(page, "AndroidSwipeRefreshLayout");
    return {
      pulls: props.enabled !== false,
      color: color(props.colors?.[0]),
      ground: color(props.progressBackgroundColor),
      // SwipeRefreshLayout.java: CIRCLE_DIAMETER and CIRCLE_DIAMETER_LARGE.
      size: props.size === "large" ? 56 : 40
    };
  },
  Modal: (page) => {
    const box = find(page, "ModalHostView");
    return { opacity: box.children[0].props.opacity ?? 1, test: box.props.testID };
  },
  ScrollView: (page) => {
    const across = page.some(
      (node) => node.family.name === "AndroidHorizontalScrollView"
    );
    const node = find(page, across ? "AndroidHorizontalScrollView" : "RCTScrollView"),
      { props } = node,
      hold = props.maintainVisibleContentPosition;
    return {
      across,
      moves: props.scrollEnabled !== false,
      pages: props.pagingEnabled === true,
      interval: props.snapToInterval,
      offsets: props.snapToOffsets,
      align: props.snapToAlignment,
      start: props.snapToStart !== false,
      end: props.snapToEnd !== false,
      one: props.disableIntervalMomentum === true,
      // Android's own rate, which "normal" names.
      rate: props.decelerationRate ?? 0.985,
      over: props.overScrollMode,
      nested: props.nestedScrollEnabled === true,
      offset: props.contentOffset,
      hold: hold && [hold.minIndexForVisible, hold.autoscrollToTopThreshold],
      throttle: props.scrollEventThrottle,
      fill: color(props.endFillColor),
      bar:
        (across
          ? props.showsHorizontalScrollIndicator
          : props.showsVerticalScrollIndicator) !== false,
      opacity: node.children[0].props.opacity ?? 1,
      // The box around a header lies above the other rows.
      sticky: node.children[0].children.flatMap((row, i) =>
        row.props.zIndex === 10 ? [i] : []
      ),
      barStays: props.persistentScrollbar === true,
      // ReactScrollViewManager takes one length, or one for each end.
      fades: [
        props.fadingEdgeLength?.start ?? props.fadingEdgeLength ?? 0,
        props.fadingEdgeLength?.end ?? props.fadingEdgeLength ?? 0
      ],
      follows: props.scrollsChildToFocus !== false
    };
  },
  Image: picture,
  ImageBackground: picture,
  Text: (page) => {
    const { props } = find(page, "RCTText");
    return {
      text: words(page),
      lines: props.numberOfLines ?? 0,
      selectable: props.selectable === true,
      ends: props.ellipsizeMode ?? "tail",
      // TextLayoutManager.kt: a text gets no smaller than 4, or than the given share.
      fits: props.adjustsFontSizeToFit === true && [
        props.minimumFontScale == null
          ? 4
          : Math.max(props.minimumFontScale * (props.fontSize ?? 14), 1)
      ],
      marks: color(props.selectionColor),
      scaled: scaled(props)
    };
  }
};

let chosen: number[] | null = null;
let written: string | null = null;

export const mountControl: Controls = async (draw, name) => {
  // A field hears of its selection with a command.
  const heard = globalThis as any;
  chosen = written = null;
  heard.commandSent = (command: string, [, text, start, end]: any[]) => {
    if (command === "setTextAndSelection") {
      chosen = [start, end];
      written = text ?? written;
    }
  };
  const rootTag = await show(createElement(draw));
  return {
    facts: () => readers[name](nodes(rootTag)),
    close: () => {
      heard.commandSent = undefined;
    }
  };
};
