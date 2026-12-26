import { print } from "ziran";

const frame = document.createElement("iframe");
document.body.append(frame);
const child = frame.contentDocument!;

function report(event: any) {
  print(
    [
      event.type,
      document.hidden,
      document.visibilityState,
      event.target === document,
      event.bubbles,
      event.cancelable,
      event.isTrusted
    ].join(" ")
  );
}

document.addEventListener("visibilitychange", report);
(document as any).onvisibilitychange = () =>
  print("handler " + document.visibilityState);
window.addEventListener("visibilitychange", () => print("window " + document.hidden));
child.addEventListener("visibilitychange", () =>
  print("frame " + child.visibilityState)
);
print("initial " + document.hidden + " " + document.visibilityState);
export default (
  <window title="Page visibility" w={200} h={100}>
    <main>Visibility</main>
  </window>
);
