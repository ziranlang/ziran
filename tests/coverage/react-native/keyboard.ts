import type { Case } from "./case.ts";

// Dispatch the same device notifications to the mounted scroll view and to
// public Keyboard listeners. No handler is invoked directly by the fixture.
export const keyboardView = (R: any, create: any, log: any[]) => {
  const record = (name: string) => (event: any) => {
    const { duration, easing, endCoordinates } = event;
    const { screenX, screenY, width, height } = endCoordinates;
    log.push([name, duration, easing, screenX, screenY, width, height]);
  };
  return create(R.ScrollView, {
    style: { width: 64, height: 40 },
    onKeyboardWillShow: record("showing"),
    onKeyboardWillHide: record("hiding"),
    onKeyboardDidShow: record("shown"),
    onKeyboardDidHide: record("hidden")
  });
};

export const keyboard = (R: any, log: any[]): Case[] => [
  {
    id: "ScrollView.keyboard notifications",
    covers: [
      "ScrollViewProps.onKeyboardWillShow",
      "ScrollViewProps.onKeyboardWillHide",
      "ScrollViewProps.onKeyboardDidShow",
      "ScrollViewProps.onKeyboardDidHide",
      "KeyboardEvent.duration",
      "KeyboardEvent.easing",
      "KeyboardEvent.endCoordinates",
      "KeyboardMetrics.screenX",
      "KeyboardMetrics.screenY",
      "KeyboardMetrics.width",
      "KeyboardMetrics.height",
      "AndroidKeyboardEvent.duration",
      "AndroidKeyboardEvent.easing",
      "AndroidKeyboardEvent.endCoordinates",
      "Keyboard.addListener",
      "Keyboard.metrics",
      "Keyboard.isVisible"
    ],
    run: () => {
      const K = R.Keyboard;
      const calls: any[] = [];
      const listener = K.addListener("keyboardDidShow", (event: any) =>
        calls.push(event.endCoordinates.height)
      );
      const notify = (height: number) => {
        const event = {
          duration: height ? 150 : 90,
          easing: "keyboard",
          endCoordinates: { screenX: 3, screenY: 720 - height, width: 360, height }
        };
        R.DeviceEventEmitter.emit(
          height ? "keyboardWillShow" : "keyboardWillHide",
          event
        );
        const before = K.isVisible();
        R.DeviceEventEmitter.emit(
          height ? "keyboardDidShow" : "keyboardDidHide",
          event
        );
        return [before, K.isVisible(), K.metrics() ?? null];
      };
      const first = [notify(240), notify(0)];
      listener.remove();
      const second = [notify(180), notify(0)];
      if (log.length !== 8 || calls.length !== 1) {
        throw Error(`Incomplete keyboard dispatch ${JSON.stringify([log, calls])}`);
      }
      return [log, calls, first, second];
    }
  }
];
