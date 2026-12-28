import { signal } from "ziran";

const clicked = signal(false);
const row = "display:block;width:200px;height:50px";
export default () => (
  <window title={clicked.value ? "Cursor clicked" : "Cursor ready"} w={400} h={360}>
    <div style="position:absolute;top:60px;left:220px;width:150px;height:48px;z-index:2">
      <button style="width:70px;height:48px" onClick={() => (clicked.value = true)}>
        Tab
      </button>
    </div>
    <div
      style="position:absolute;top:60px;left:220px;width:150px;height:48px;z-index:1"
      onPointerDown={() => false}
    />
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
    <div
      style="display:flex;flex-direction:row;width:200px;height:50px"
      onPointerDown={() => false}
    >
      <div role="button" style="width:80px;height:50px" onPointerDown={() => true}>
        Press
      </div>
      <div style="width:80px;height:50px" />
    </div>
    <input id="choice" type="checkbox" />
  </window>
);
