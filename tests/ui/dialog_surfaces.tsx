import { signal } from "ziran";
import { Dialog } from "ziran/ui/dialog";

// Match the component's field focus and light dismissal explicitly on a raw dialog.
const active = signal("");

function show(id: string) {
  active.value = id;
  console.log("show " + id);
}

function cancel() {
  console.log("cancel " + active.value);
  active.value = "";
}

export default (
  <window title="Dialog surfaces" w={390} h={844}>
    <button id="open-raw" onClick={() => show("raw")}>
      Raw
    </button>
    <button id="open-composed" onClick={() => show("composed")}>
      Composed
    </button>
    <dialog
      id="raw"
      open={active.value === "raw"}
      aria-label="Edit"
      initialFocus="field"
      closedby="any"
      width={300}
      onCancel={cancel}
    >
      <button id="raw-close" onClick={cancel}>
        Close
      </button>
      <input id="raw-name" aria-label="Name" />
      <button id="raw-save" type="submit" onClick={() => (active.value = "")}>
        Save
      </button>
    </dialog>
    <Dialog
      id="composed"
      open={() => active.value === "composed"}
      label={() => "Edit"}
      width={() => 300}
      onCancel={cancel}
    >
      <input id="composed-name" autoFocus aria-label="Name" />
      <button id="composed-save" type="submit" onClick={() => (active.value = "")}>
        Save
      </button>
    </Dialog>
  </window>
);
