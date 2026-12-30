import { signal } from "ziran";

const value = signal("one two");

// tests/windows/menu.c right-clicks the field at (20,20), the text at (20,60) and the
// empty corner. The title tells what the field holds.
export default (
  <window title={"value: " + value.value} w={320} h={160} bg="#ffffff">
    <input
      value={value.value}
      onInput={(text: string) => (value.value = text)}
      style="position:absolute;left:8px;top:8px;width:300px;height:28px;font-size:16px"
    />
    <p style="position:absolute;left:8px;top:50px;margin:0;font-size:16px;color:#000000;user-select:text">
      Some words
    </p>
  </window>
);
