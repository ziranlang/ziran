import { signal } from "ziran";

// The same dialog with each closedby. dialog_closedby.html is the page a browser
// shows for it; both must tell the same.
const open = signal(""),
  modes = ["any", "closerequest", "none", "wrong", ""];
const show = (name: string) => {
  open.value = name;
  console.log(name === "" ? "closed" : "open " + name);
};

export default () => (
  <window title="Closed by" w={400} h={600}>
    {modes.map((mode, index) => (
      <button
        id={"show-" + index}
        style="height:40px"
        onClick={() => show("d" + index)}
      >
        {"Show " + index}
      </button>
    ))}
    {modes.map((mode, index) => (
      <dialog
        id={"d" + index}
        closedby={mode === "" ? undefined : mode}
        open={open.value === "d" + index}
        onCancel={() => {
          console.log("cancel");
          show("");
        }}
        width={200}
        height={100}
      >
        <button id={"close-" + index} style="height:40px" onClick={() => show("")}>
          {"Close " + index}
        </button>
      </dialog>
    ))}
  </window>
);
