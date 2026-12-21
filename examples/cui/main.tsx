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
  view
} from "../../modules/cui/cui";

const surface = create("sampling-console");
let name = "";
let target = 45;
let dark = false;
let reset = false;
let samples = [34, 49, 37, 58, 45, 72, 54];

function draw(): void {
  column(surface, 24, 12, () => {
    heading(surface, "Sampling console");
    text(surface, "Set a target and add it to the sample history.");
    name = input(surface, "series", "Name this series", name);
    target = slider(surface, "target", "Target", target, 0, 100);
    text(surface, `Target ${Math.round(target)} · ${samples.length} samples`);
    row(surface, 0, 8, () => {
      if (button(surface, "record", "Record sample")) {
        if (samples.length === 24) {
          for (let i = 1; i < samples.length; i++) {
            samples[i - 1] = samples[i];
          }
          samples[23] = Math.round(target);
        } else {
          samples.push(Math.round(target));
        }
      }
      if (button(surface, "reset", "Clear history")) {
        reset = true;
      }
      if (button(surface, "theme", "Switch theme")) {
        dark = !dark;
      }
    });
    text(surface, name.length ? name : "Sample history");
    lineChart(surface, "samples", name.length ? name : "Sample", samples, 140);
    reset = dialog(surface, "Clear history?", reset, () => {
      text(surface, "Remove every recorded sample from this session.");
      if (button(surface, "confirm", "Clear samples")) {
        samples = [];
        return false;
      }
      return button(surface, "cancel", "Cancel") ? false : undefined;
    });
  });
}

export function Screen() {
  return <main style="width:100%;height:100vh">{view(surface, draw, () => dark)}</main>;
}

export default (
  <window title="CUI Sampling Console" w={640} h={480} style="margin:0">
    <Screen />
  </window>
);
