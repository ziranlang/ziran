import { readData, signal } from "ziran";
import { App as PracticeView, appearance } from "./view";
import { practiceService, practiceServicePending, startPractice } from "./state";

const language = signal(0);
let frame: (() => boolean) | undefined;

function runFrame(): boolean {
  if (frame === undefined) {
    language.value = readData("entity", "language", 0);
    frame = startPractice();
    return true;
  }
  return frame();
}

export function App() {
  return <PracticeView frame={runFrame} locale={() => language.value} />;
}

/** The installed link service (api 1): the identity probe plus the
    xyz.waozi.habits.links version 1 operations of the active Entity
    account. The app runtime hosts the real replica and signed sync; a
    transport forwards service requests into this export. */
export function PracticeService(request: string): string {
  return practiceService(request);
}

/** Lets the host stop hidden frames once the service's local write and upload finish. */
export function PracticeServicePending(): boolean {
  return practiceServicePending();
}

export default (
  <window
    title="Practice"
    w={720}
    h={760}
    bg={
      appearance.result.value.state === "ready"
        ? appearance.result.value.theme.colors.window
        : undefined
    }
  >
    <App />
  </window>
);
