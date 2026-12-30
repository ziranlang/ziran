import { exerciseEvent, eventMethods } from "./synthetic.ts";
import { listeners, responderProps } from "./responders.ts";
import type { Case } from "./case.ts";

// Use a separate mounted surface for each control. Host adapters dispatch into
// the handlers installed by the renderer, never into the fixture callbacks.
export const controls = [
  "View",
  "Image",
  "Pressable",
  "TextInput",
  "ScrollView",
  "Switch",
  "ActivityIndicator",
  "ProgressBarAndroid",
  "ImageBackground",
  "KeyboardAvoidingView",
  "DrawerLayoutAndroid",
  "RefreshControl",
  "Text",
  "unstable_NativeText"
];
const contacts = ["TouchStart", "TouchMove", "TouchEnd", "TouchCancel"];
export const pointerPhases = {
  PointerDown: ["PointerDown"],
  PointerUp: ["PointerUp"],
  PointerCancel: ["PointerCancel"],
  PointerEnter: ["PointerOver", "PointerEnter"],
  PointerMove: ["PointerMove"],
  PointerLeave: ["PointerOut", "PointerLeave"]
};
const coordinates = [
  "clientX",
  "clientY",
  "offsetX",
  "offsetY",
  "pageX",
  "pageY",
  "x",
  "y",
  "pointerType",
  "button",
  "detail",
  "ctrlKey",
  "shiftKey",
  "altKey",
  "metaKey",
  "buttons",
  "pressure",
  "tangentialPressure",
  "pointerId",
  "isPrimary",
  "screenX",
  "screenY",
  "tiltX",
  "tiltY",
  "twist",
  "width",
  "height"
];
const actions = [
  "Focus",
  "Blur",
  "TouchStart",
  "PointerDown",
  "TouchMove",
  "TouchEnd",
  "PointerUp",
  "TouchCancel",
  "PointerCancel",
  "PointerEnter",
  "PointerMove",
  "PointerLeave",
  "Click"
];
export const eventControl = (
  native: any,
  create: any,
  component: string,
  log: any[],
  responses: any[]
) => {
  let firstClick = true;
  const props: any = {
    ...responderProps(component, responses),
    onLayout: (event: any) => {
      const { x, y, width, height } = event.nativeEvent.layout;
      log.push([
        "onLayout",
        x,
        y,
        width,
        height,
        ...(component === "View" ? [exerciseEvent(event)] : [])
      ]);
    },
    nativeID: `event-${component}`
  };
  for (const action of [...actions, "PointerOver", "PointerOut"]) {
    for (const suffix of ["Capture", ""]) {
      const name = `on${action}${suffix}`;
      props[name] = (event: any) => {
        if (component === "View" && name === "onClickCapture" && firstClick) {
          firstClick = false;
          event.stopPropagation();
          log.push([name, event.isPropagationStopped()]);
          return;
        }
        if (
          !suffix &&
          (component === "View" || component === "TextInput") &&
          (action === "Focus" || action === "Blur")
        ) {
          log.push([name, exerciseEvent(event)]);
          return;
        }
        if (action.startsWith("Pointer")) {
          log.push([
            name,
            ...coordinates.map((key) => event.nativeEvent[key]),
            ...(component === "View" && name === "onPointerMove"
              ? [exerciseEvent(event)]
              : [])
          ]);
          return;
        }
        if (contacts.includes(action)) {
          const {
            identifier,
            pageX,
            pageY,
            locationX,
            locationY,
            touches,
            changedTouches,
            timestamp
          } = event.nativeEvent;
          const point = (p: any) => [p.identifier, p.pageX, p.pageY];
          log.push([
            name,
            identifier,
            pageX,
            pageY,
            locationX,
            locationY,
            touches.map(point),
            changedTouches.map(point),
            typeof timestamp,
            ...(component === "View" && name === "onTouchEnd"
              ? [exerciseEvent(event)]
              : [])
          ]);
          return;
        }
        log.push(
          !event.nativeEvent
            ? "missing nativeEvent"
            : action === "Click"
              ? `${name} ${event.nativeEvent.pageX},${event.nativeEvent.pageY}`
              : name
        );
      };
    }
  }
  if (component === "Image" || component === "ImageBackground") {
    props.source = { uri: "a.png" };
  }
  if (component === "ActivityIndicator" || component === "ProgressBarAndroid") {
    props.animating = false;
  }
  if (component === "DrawerLayoutAndroid") {
    props.renderNavigationView = () => create(native.View, {});
  }
  if (component.endsWith("Text")) {
    return create(native[component], props, "words");
  }
  if (component === "RefreshControl") {
    props.refreshing = true;
    return create(native.ScrollView, {
      refreshControl: create(native.RefreshControl, props)
    });
  }
  return create(native[component], props);
};

function eventCoverage(component: string, action: string) {
  if (action === "CancelClick") {
    return [
      "PointerEvent.stopPropagation",
      "PointerEvent.isPropagationStopped",
      "ViewProps.onClickCapture"
    ];
  }
  if (action === "Layout") {
    const ids = [`${component}Props.onLayout`];
    if (component === "View") {
      ids.push(
        ...eventMethods("LayoutChangeEvent"),
        ...eventMethods("NativeSyntheticEvent"),
        "NativeSyntheticEvent.nativeEvent",
        "LayoutChangeEvent.nativeEvent",
        "LayoutRectangle.x",
        "LayoutRectangle.y",
        "LayoutRectangle.width",
        "LayoutRectangle.height"
      );
    }
    if (component === "Image") {
      ids.push("ImagePropsBase.onLayout");
    }
    return ids;
  }
  if (action.startsWith("Pointer")) {
    const phases: string[] = (pointerPhases as any)[action];
    const ids = phases.flatMap((phase) => [
      `${component}Props.on${phase}Capture`,
      `${component}Props.on${phase}`
    ]);
    if (component === "View") {
      ids.push(
        ...(action === "PointerMove" ? eventMethods("PointerEvent") : []),
        "PointerEvent.nativeEvent",
        ...coordinates.map((k) => `NativePointerEvent.${k}`),
        "NativeUIEvent.detail"
      );
    }
    return ids;
  }
  // Pressability replaces the bubbling click handler on these controls.
  const handlers =
    action === "Click" && ["Pressable", "TextInput"].includes(component)
      ? ["onClickCapture"]
      : [`on${action}Capture`, `on${action}`];
  const covered = handlers.map((name) => `${component}Props.${name}`);
  if (
    (component === "View" || component === "TextInput") &&
    (action === "Focus" || action === "Blur")
  ) {
    covered.push(
      ...eventMethods((component === "View" ? "" : component) + action + "Event")
    );
  }
  if (component === "View" && action === "TouchEnd") {
    covered.push(...eventMethods("GestureResponderEvent"));
  }
  if (contacts.includes(action) && component === "View") {
    covered.push(
      "GestureResponderEvent.nativeEvent",
      ...[
        "identifier",
        "pageX",
        "pageY",
        "locationX",
        "locationY",
        "touches",
        "changedTouches",
        "timestamp"
      ].map((name) => `NativeTouchEvent.${name}`)
    );
  }
  return covered;
}

export const events = (send: (component: string, action: string) => any): Case[] =>
  controls.flatMap((component) =>
    [
      ...actions.slice(0, -1),
      "Layout",
      ...(listeners(component).length ? ["Responder"] : []),
      ...(component === "View" ? ["CancelClick"] : []),
      // React Native's Text has no click of its own, only a press.
      ...(component === "Text" ? [] : ["Click"])
    ].map((action) => ({
      id: `${component}.${action} dispatch`,
      covers:
        action === "Responder"
          ? listeners(component).map((name) => `${component}Props.${name}`)
          : eventCoverage(component, action),
      run: () => {
        // Cancel a second contact after the first has been released.
        if (action === "TouchCancel") {
          send(component, "TouchStart");
          send(component, "TouchMove");
        }
        return send(component, action);
      }
    }))
  );
