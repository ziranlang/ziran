import type { Case } from "./case.ts";
import { eventTargets } from "./synthetic.ts";

/** The views that events name: `target` is the touched one, `currentTarget` the one that
 * listens. Each control stands in a view that hears of its touches, too. */
export const targetControls = ["View", "Text", "Pressable", "TouchableWithoutFeedback"];
export const targetID = (name: string) => `target-${name}`;
export const targetTag = (name: string) => 8001 + 10 * targetControls.indexOf(name);

const told = /^on(Touch|Focus|Blur|Responder(Grant|Release)|Layout)/;
const touches = ["onTouchStart", "onTouchStartCapture", "onTouchEnd"];
/** What each control is sent, in this order. */
export const targetEvents: Record<string, string[]> = {
  View: ["Touch", "PointerMove", "Focus", "Click", "Layout", "AccessibilityAction"],
  Text: ["Touch"],
  Pressable: ["Touch"],
  TouchableWithoutFeedback: ["Focus", "Blur"]
};

export function targetTree(R: any, create: any, name: string, log: any[]) {
  const refs: any = { around: { current: null }, inside: { current: null } };
  const watch = (place: string, action: string) => (event: any) => {
    const own = event.currentTarget;
    log.push([
      place,
      action,
      event.target?.id,
      own?.id,
      own?.nodeName,
      event.target?.parentNode?.id ?? "none",
      own === refs[place].current,
      typeof event.timeStamp,
      // The host names the view by its number.
      ...(told.test(action)
        ? [event.nativeEvent.target === R.findNodeHandle(event.target)]
        : [])
    ]);
    // A listener that answers for the responder has to agree.
    return true;
  };
  const listen = (place: string, names: string[]) =>
    Object.fromEntries(names.map((action) => [action, watch(place, action)]));
  const own: Record<string, string[]> = {
    View: [
      ...touches,
      "onStartShouldSetResponder",
      "onResponderGrant",
      "onResponderRelease",
      "onPointerMove",
      "onFocus",
      "onClick",
      "onLayout",
      "onAccessibilityAction"
    ],
    Text: [...touches, "onPress"],
    Pressable: [...touches, "onPress", "onPressIn"],
    TouchableWithoutFeedback: ["onFocus", "onBlur"]
  };
  const props: any = {
    nativeID: targetID(name),
    ref: refs.inside,
    ...listen("inside", own[name])
  };
  if (name === "View") {
    props.accessibilityActions = [{ name: "activate" }];
  } else if (name === "Text") {
    props.children = "words";
  } else if (name === "TouchableWithoutFeedback") {
    // It has no view of its own and gives its handlers to the one inside.
    props.children = create(R.View, { ref: props.ref });
    delete props.ref;
  }
  return create(
    R.View,
    {
      nativeID: "around-" + name,
      ref: refs.around,
      ...listen("around", [
        ...touches,
        "onStartShouldSetResponderCapture",
        "onPointerMove",
        "onFocus",
        "onClick"
      ]),
      // The control inside keeps the contact.
      onStartShouldSetResponderCapture: (event: any) => {
        watch("around", "onStartShouldSetResponderCapture")(event);
        return false;
      }
    },
    create(R[name], props)
  );
}

const types: Record<string, string[]> = {
  View: ["ResponderSyntheticEvent", "AccessibilityActionEvent"],
  Text: [],
  Pressable: [],
  TouchableWithoutFeedback: []
};

/** SEND lets the host tell a control of its events and answers what the listeners saw. */
export const targetCases = (send: (name: string) => any): Case[] =>
  targetControls.map((name) => ({
    id: `${name} event targets`,
    covers: [
      ...types[name].flatMap(eventTargets),
      ...targetEvents[name]
        .filter((event) => name.startsWith("Touchable") && /Focus|Blur/.test(event))
        .map((event) => `${name}Props.on${event}`),
      // The order of a press among the listeners of touches.
      ...(name === "Text" || name === "Pressable" ? [`${name}Props.onPress`] : []),
      ...(name === "View"
        ? [
            "GestureResponderEvent.timeStamp",
            "NativeSyntheticEvent.timeStamp",
            "NativeTouchEvent.target",
            "TargetedEvent.target"
          ]
        : [])
    ],
    run: () => send(name)
  }));
