import type { Case } from "./case.ts";
import { controlTree } from "./accessibility.ts";

// The inner responder takes the start. The outer responder wants the move.
// Exercise refusal and acceptance on separate surfaces to isolate responder state.
const children = [
  "View",
  "Image",
  "ImageBackground",
  "ActivityIndicator",
  "ProgressBarAndroid",
  "DrawerLayoutAndroid",
  "KeyboardAvoidingView",
  "Text",
  "unstable_NativeText",
  "RefreshControl"
];
// ImageBackground hands its listeners to the picture beside its children, so it never
// asks an inner view for the contact.
const parents = [
  "View",
  "KeyboardAvoidingView",
  "DrawerLayoutAndroid",
  "Pressable",
  "RefreshControl"
];
export const transfers = [
  ...children.map((child) => ({
    child,
    parent: "View",
    name: child,
    key: "onResponderTerminationRequest"
  })),
  // Pressable answers for itself, and asks its own property.
  { child: "Pressable", parent: "View", name: "Pressable", key: "cancelable" },
  ...parents.map((parent) => ({
    child: "View",
    parent,
    name: parent,
    key: "onResponderReject"
  }))
].flatMap((pair, i) =>
  [false, true].map((allow) => ({
    ...pair,
    allow,
    tag: 18001 + i * 20 + (allow ? 10 : 0)
  }))
);
export type Transfer = (typeof transfers)[number];

export function transferTree(R: any, create: any, test: Transfer, log: any[]) {
  const listener =
    (role: string, action: string, answer = false) =>
    (event: any) => {
      log.push([
        role,
        action,
        event.nativeEvent.pageX,
        event.nativeEvent.touches.length
      ]);
      return answer;
    };
  const handlers = (role: string) => ({
    nativeID: `${role}-${test.tag}`,
    onResponderGrant: listener(role, "grant"),
    onResponderTerminate: listener(role, "terminate"),
    onResponderMove: listener(role, "move"),
    onResponderRelease: listener(role, "release")
  });
  const inner = controlTree(R, create, test.child, {
    ...handlers("inner"),
    onStartShouldSetResponder: listener("inner", "start", true),
    onResponderTerminationRequest: listener("inner", "request", test.allow),
    ...(test.key === "cancelable" ? { cancelable: test.allow } : {})
  });
  return controlTree(R, create, test.parent, {
    ...handlers("outer"),
    onMoveShouldSetResponder: listener("outer", "claim", true),
    onMoveShouldSetResponderCapture: listener("outer", "capture"),
    onResponderReject: listener("outer", "reject"),
    children: inner
  });
}

export function transferCases(run: (test: Transfer) => any[]): Case[] {
  return transfers.map((test) => ({
    id: `${test.name} ${test.key} ${test.allow ? "accepted" : "refused"}`,
    covers: [
      `${test.name}Props.${test.key}`,
      ...(test.parent === "Pressable"
        ? ["", "Capture"].map((end) => `PressableProps.onMoveShouldSetResponder${end}`)
        : [])
    ],
    run: () => {
      const log = run(test);
      if (
        test.key !== "cancelable" &&
        (!log.some((row) => row[1] === "request") ||
          !log.some((row) => row[1] === (test.allow ? "terminate" : "reject")) ||
          // Pressable takes the release itself.
          (!(test.allow && test.parent === "Pressable") &&
            !log.some(
              (row) =>
                row[0] === (test.allow ? "outer" : "inner") && row[1] === "release"
            )))
      ) {
        throw Error(`Incomplete handoff ${JSON.stringify(log)}`);
      }
      return log;
    }
  }));
}
