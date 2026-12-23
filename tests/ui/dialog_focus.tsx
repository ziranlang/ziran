import { signal } from "ziran";

// The focus of the Dialog of ziran/ui. A dialog with a field opens from the first button, one without from the second.
const open = signal("");
const show = (name: string) => {
  open.value = name;
  console.log("open " + (name || "nothing"));
};

export default () => (
  <window title="Dialog focus" w={400} h={600}>
    <button id="ask" style="height:60px" onClick={() => show("field")}>
      Ask
    </button>
    <button id="tell" style="height:60px" onClick={() => show("note")}>
      Tell
    </button>
    <dialog id="field" initialFocus="field" open={open.value === "field"}>
      <button id="field-close" onClick={() => show("")}>
        Close
      </button>
      <form
        onSubmit={() => {
          console.log("sent");
          show("");
        }}
      >
        <input id="name" onInput={(value: string) => console.log("typed " + value)} />
      </form>
    </dialog>
    <dialog id="note" initialFocus="field" open={open.value === "note"}>
      <button id="note-close" onClick={() => show("")}>
        Close
      </button>
      <p>Read this.</p>
    </dialog>
  </window>
);
