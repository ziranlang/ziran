// Prints every frame. hidden_window.py checks that a hidden window draws none of them.
import { print, signal } from "ziran";

const count = signal(0);

export default (
  <window title="Hidden window" w={200} h={100}>
    <div
      onFrame={() => {
        count.value++;
        print("frame");
        return true;
      }}
    >
      {() => String(count.value)}
    </div>
  </window>
);
