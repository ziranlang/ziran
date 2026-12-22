// Asks the view hosts while the program starts and again from an event.
import { bounds, focus, viewport } from "ziran";

function attempt(call: () => unknown) {
  try {
    return call();
  } catch (error) {
    return String(error);
  }
}

console.log(
  "start " +
    JSON.stringify([
      viewport(),
      attempt(() => bounds("field")),
      attempt(() => focus("field"))
    ])
);

function ask() {
  focus("field", 2);
  console.log(
    "asked " + JSON.stringify([viewport(), bounds("field"), bounds("none") ?? null])
  );
}

export default (
  <window title="hosts" w={393} h={745}>
    <div padding={16}>
      <button onClick={ask}>ask</button>
      <div height={100} />
      <input id="field" aria-label="field" defaultValue="hello" />
      <div height={2000} />
    </div>
  </window>
);
