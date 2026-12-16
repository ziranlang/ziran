import { env } from "../../modules/process/command";
import { sleep } from "../../modules/process/process";

export function address() {
  const url = env("ZX_EXAMPLE_WS_URL");
  if (!url) {
    throw new Error("Set ZX_EXAMPLE_WS_URL to the loopback echo peer");
  }
  return url;
}

export function nextEvent(poll: (id: number) => any, id: number) {
  for (let i = 0; i < 500; i++) {
    const event = poll(id);
    if (
      event.state !== "pending" &&
      !(event.state === "events" && !event.messages.length && !event.closed)
    ) {
      return event;
    }
    sleep(10);
  }
  throw new Error("WebSocket event timed out");
}
