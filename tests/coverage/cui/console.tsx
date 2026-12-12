import {
  button,
  column,
  create,
  dialog,
  heading,
  input,
  lineChart,
  row,
  slider,
  text,
  textarea,
  view
} from "../../../modules/cui/cui";

const consoleView = create("console");
const monitor = create("monitor");
let name = "";
let notes = "";
let level = 25;
let samples = [15, 30, 20];
let open = false;
let dark = false;

function draw() {
  column(consoleView, 16, 8, () => {
    heading(consoleView, "Recording");
    name = input(consoleView, "name", "Series name", name);
    notes = textarea(consoleView, "notes", "Notes", notes, 90);
    level = slider(consoleView, "gain", "Gain", level, 0, 100);
    row(consoleView, 0, 10, () => {
      if (button(consoleView, "record", "Record")) {
        samples.push(level);
      }
      if (button(consoleView, "clear", "Clear")) {
        open = true;
      }
      if (button(consoleView, "theme", "Theme")) {
        dark = !dark;
      }
    });
    text(consoleView, `Samples ${samples.length} at ${Math.round(level)}`);
    lineChart(consoleView, "history", name.length ? name : "History", samples, 120);
    open = dialog(consoleView, "Clear samples?", open, () => {
      if (button(consoleView, "confirm", "Confirm")) {
        samples = [];
        return false;
      }
      return true;
    });
  });
}

function status() {
  text(monitor, `Notes ${notes.length}`);
}

export default (
  <window title="CUI coverage" w={640} h={640} style="margin:0">
    <main style="width:100%;height:540px">{view(consoleView, draw, () => dark)}</main>
    <div style="width:100%;height:60px">{view(monitor, status)}</div>
  </window>
);
