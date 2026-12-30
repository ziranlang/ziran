// Claim one contact at the start and the next only when the finger moves.
// ScrollView owns both start decisions. Switch owns the bubbling one.
export function listeners(component: string) {
  // Pressability owns the rest of these two.
  if (component === "Pressable" || component === "TextInput") {
    return ["onStartShouldSetResponderCapture", "onResponderStart", "onResponderEnd"];
  }
  const names = [
    "onResponderGrant",
    "onResponderMove",
    "onResponderEnd",
    "onResponderRelease",
    "onResponderTerminate"
  ];
  if (component !== "ScrollView") {
    names.push("onStartShouldSetResponderCapture", "onResponderStart");
  }
  if (component !== "Switch") {
    names.push("onMoveShouldSetResponderCapture", "onMoveShouldSetResponder");
  }
  if (component !== "ScrollView" && component !== "Switch") {
    names.push("onStartShouldSetResponder");
  }
  return names;
}

export function responderProps(component: string, log: any[]) {
  let starts = 0;
  const props: any = {};
  for (const name of listeners(component)) {
    props[name] = (event: any) => {
      const { pageX, pageY, touches } = event.nativeEvent;
      log.push([name, pageX, pageY, touches.length]);
      if (name === "onStartShouldSetResponder") {
        return ++starts === 1;
      }
      return name === "onMoveShouldSetResponder";
    };
  }
  return props;
}
