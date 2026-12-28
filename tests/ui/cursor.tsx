import { signal } from "ziran";

const clicked = signal(false);
const row = "display:block;width:200px;height:50px";
export default () => (
  <window title={clicked.value ? "Cursor clicked" : "Cursor ready"} w={400} h={360}>
    <div
      id={clicked.value ? "after" : "before"}
      style={row}
      onClick={() => (clicked.value = true)}
    >
      <div
        id={clicked.value ? "new-child" : "old-child"}
        style="width:100px;height:40px"
      >
        Click
      </div>
    </div>
    <input id="editor" style={row} />
    <button disabled style={row}>
      Disabled
    </button>
    <button style={row}>Button</button>
    <label for="choice" style={row}>
      Toggle
    </label>
    <div style={row} onPointerDown={() => true}>
      Press
    </div>
    <input id="choice" type="checkbox" />
  </window>
);
