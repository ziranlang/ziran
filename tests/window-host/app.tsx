import { native } from "ziran";

function unexpected(): void {
  throw new Error("The unsupported request invoked its listener");
}

export function requests() {
  const available = native("window.pictureInPictureAvailable") as () => boolean;
  const enter = native("window.enterPictureInPicture") as () => boolean;
  const playback = native("window.backgroundPlayback") as (
    enabled: boolean,
    status: string,
    listener: () => void
  ) => boolean;
  const screen = native("window.keepScreenOn") as (enabled: boolean) => boolean;
  return [
    available(),
    enter(),
    playback(true, "playing", unexpected),
    playback(false, "", unexpected),
    screen(true),
    screen(false)
  ];
}

export function configure(): void {
  const configurePicture = native("window.pictureInPicture") as (
    enabled: boolean,
    listener: () => void
  ) => void;
  configurePicture(true, unexpected);
}

export function tilt() {
  return (native("window.tilt") as () => { x: number; y: number })();
}

export function accessibility() {
  return (native("window.accessibilityEnabled") as () => boolean)();
}

// Both operations must resolve before the runner opens a window.
export function beforeOpen() {
  const measure = native("window.textSize") as (
    text: string,
    size: number,
    weight: number
  ) => unknown;
  const panel = native("window.panel") as (id: string, title: string) => unknown;
  if (panel("not-open", "") !== null) {
    throw new Error("Unexpected panel");
  }
  const detach = native("window.detachPopover") as (id: string) => boolean;
  const control = native("window.control") as (action: string) => boolean;
  const position = native("window.position") as () =>
    { x: number; y: number } | undefined;
  if (control("available") || control("move") || position()) {
    throw new Error("No open window");
  }
  return [measure("A", 14, 400) === undefined, typeof detach === "function"];
}

export function invalidPlayback() {
  return (native("window.backgroundPlayback") as () => boolean)();
}

export default function App() {
  let picture = "";
  let sensor = "";
  let state = "";
  try {
    configure();
  } catch (error) {
    picture = String(error);
  }
  try {
    tilt();
  } catch (error) {
    sensor = String(error);
  }
  try {
    accessibility();
  } catch (error) {
    state = String(error);
  }
  return (
    <main>
      <p id="requests">{JSON.stringify(requests())}</p>
      <p id="picture">{picture}</p>
      <p id="sensor">{sensor}</p>
      <p id="state">{state}</p>
    </main>
  );
}
