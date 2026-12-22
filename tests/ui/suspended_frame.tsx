import { signal } from "ziran";
import { cancel, poll, start } from "ziran/http/text";

const state = signal("waiting");
const taps = signal(0);
let request = -1;

function frame(): boolean {
  if (state.value !== "waiting") {
    return false;
  }
  if (request < 0) {
    const started = start({
      url: "http://127.0.0.1/reply",
      method: "GET",
      headers: [],
      body: "",
      timeout: 10000,
      maxBytes: 1024
    });
    if (started.state === "started") {
      request = started.id;
    }
    return false;
  }
  const result = poll(request);
  if (result.state === "pending" || result.state === "started") {
    return false;
  }
  state.value = result.state === "done" ? result.body : "failed";
  return true;
}

function tap() {
  // Cancelling an unknown request calls the provider and changes nothing.
  cancel(9999);
  taps.value += 1;
}

export default (
  <window title="Suspended frame" w={320} h={240}>
    <main onFrame={frame}>
      <p id="state">{state.value}</p>
      <button id="tap" onClick={tap}>
        {"Taps " + taps.value}
      </button>
    </main>
  </window>
);
