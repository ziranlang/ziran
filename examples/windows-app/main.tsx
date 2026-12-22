import { signal } from "ziran";

const clicks = signal(0);

export default (
  <window title="Hello Windows" w={360} h={220} bg="#ffffff">
    <div padding={24}>
      <h1>Hello, Windows</h1>
      <p>Clicks: {clicks.value}</p>
      <button
        onClick={() => {
          clicks.value = clicks.value + 1;
        }}
      >
        Click me
      </button>
    </div>
  </window>
);
