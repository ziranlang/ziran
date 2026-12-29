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
  "RefreshControl"
];
export const actions = ["Focus", "Blur", "Click"];
export const eventControl = (
  native: any,
  create: any,
  component: string,
  log: string[]
) => {
  const props: any = { nativeID: `event-${component}` };
  for (const action of actions) {
    for (const suffix of ["Capture", ""]) {
      const name = `on${action}${suffix}`;
      props[name] = (event: any) =>
        log.push(
          !event.nativeEvent
            ? "missing nativeEvent"
            : action === "Click"
              ? `${name} ${event.nativeEvent.pageX},${event.nativeEvent.pageY}`
              : name
        );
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
  if (component === "RefreshControl") {
    props.refreshing = true;
    return create(native.ScrollView, {
      refreshControl: create(native.RefreshControl, props)
    });
  }
  return create(native[component], props);
};

export const events = (send: (component: string, action: string) => any): Case[] =>
  controls.flatMap((component) =>
    actions.map((action) => ({
      id: `${component}.${action} dispatch`,
      // Pressability replaces the bubbling click handler on these controls.
      covers:
        action === "Click" && ["Pressable", "TextInput"].includes(component)
          ? [`${component}Props.onClickCapture`]
          : [`${component}Props.on${action}Capture`, `${component}Props.on${action}`],
      run: () => send(component, action)
    }))
  );
