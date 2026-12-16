// A bounded real child image: state, view and one broker round trip.
import type { Element } from "ziran";
import { service } from "ziran";

const broker = service("sdk-example");
let count = 0;

export function hostedView(): Element {
  return <div id="guest-count">{() => count}</div>;
}

export function hostedCommand(request: string): string | undefined {
  if (request === '{"mode":1}') {
    return JSON.stringify({
      code: 0x41505031,
      identity: { id: "sdk-example-guest", name: "SDK example guest", icon: "" }
    });
  }
  if (request === "increment") {
    count += 1;
    return String(count);
  }
  return broker(request);
}
