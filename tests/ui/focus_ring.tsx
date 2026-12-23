/* Focus that the program moves shows a ring after a key and none after a click. */
import { focus } from "ziran";
import "./focus_ring.css";

export default () => (
  <window title="Focus ring" w={300} h={300}>
    <button id="first" onClick={() => focus("second")}>
      First
    </button>
    <button
      id="second"
      onKeyDown={(event: { key: string }) => {
        if (event.key === "a") {
          focus("third");
          return true;
        }
        return false;
      }}
    >
      Second
    </button>
    <button id="third">Third</button>
  </window>
);
