import { bounds, print, signal, viewport } from "ziran";
import { Dialog } from "ziran/ui/dialog";
import { Snackbar } from "ziran/mui/snackbar";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "./snackbar.css";

const saved = signal(false);
const failed = signal(false);
const failure = signal(
  "Sync failed. Check your connection, then try again from settings."
);
const undo = signal(false);
const dialog = signal(false);
const taps = signal(0);
const dark = signal(false);
const watched = [
  "saved",
  "failed",
  "undo",
  "saved-close",
  "failed-close",
  "undo-action",
  "undo-close",
  "page",
  "save",
  "fail",
  "again",
  "delete",
  "open",
  "ok",
  "reset",
  "dark"
];
let last = "";

/** One line per change: open toasts, their boxes and the page state. */
function report(): boolean {
  let line = `view=${viewport().width}x${viewport().height} taps=${taps.value}`;
  for (const id of watched) {
    const box = bounds(id);
    if (box && box.width > 0) {
      line += ` ${id}=${box.x},${box.y},${box.width},${box.height}`;
    }
  }
  if (line !== last) {
    last = line;
    print(line);
  }
  return false;
}

export default (
  <window title="Toast check" w={800} h={600}>
    <main
      id="toast-app"
      className={dark.value ? "toast-app mui mui-dark" : "toast-app mui mui-light"}
      style="padding-top:200px"
      onFrame={report}
    >
      <button
        id="page"
        onClick={() => {
          taps.value++;
        }}
      >
        Tap {taps.value}
      </button>
      <button
        id="save"
        onClick={() => {
          saved.value = true;
        }}
      >
        Save
      </button>
      <button
        id="fail"
        onClick={() => {
          failed.value = true;
        }}
      >
        Fail
      </button>
      <button
        id="again"
        onClick={() => {
          failure.value = "Still offline.";
        }}
      >
        Fail again
      </button>
      <button
        id="delete"
        onClick={() => {
          undo.value = true;
        }}
      >
        Delete
      </button>
      <button
        id="open"
        onClick={() => {
          dialog.value = true;
        }}
      >
        Dialog
      </button>
      <button
        id="dark"
        onClick={() => {
          dark.value = !dark.value;
        }}
      >
        Dark
      </button>
      <Dialog
        id="dialog"
        open={() => dialog.value}
        label={() => "Settings"}
        width={() => 320}
        onCancel={() => {
          dialog.value = false;
        }}
      >
        <button id="ok">Save settings</button>
        <button
          id="reset"
          onClick={() => {
            failure.value = "Settings were not saved.";
          }}
        >
          Fail settings
        </button>
      </Dialog>
      <Snackbar
        id="failed"
        open={() => failed.value}
        message={() => failure.value}
        closeLabel={() => "Dismiss"}
        autoHideDuration={0}
      />
      <Snackbar
        id="saved"
        open={() => saved.value}
        message={() => "Saved"}
        autoHideDuration={3000}
        onClose={() => {
          saved.value = false;
        }}
      />
      <Snackbar
        id="undo"
        open={() => undo.value}
        message={() => "Entry deleted"}
        action={() => "Undo"}
        onAction={() => {
          taps.value += 100;
        }}
        onClose={() => {
          undo.value = false;
        }}
        autoHideDuration={0}
      />
    </main>
  </window>
);
