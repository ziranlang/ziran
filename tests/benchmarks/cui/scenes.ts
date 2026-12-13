import {
  button,
  column,
  create,
  heading,
  input,
  lineChart,
  row,
  slider,
  text,
  textarea,
  view
} from "../../../modules/cui/cui";

// The host mounts one surface per scene and advances its real view callbacks.
export function mount(scene: string) {
  const surface = create("bench");
  let frame = 0;
  let clicks = 0;

  function draw() {
    column(surface, 16, 8, () => {
      if (scene === "counter") {
        if (button(surface, "add", "Add sample")) {
          clicks++;
        }
        text(surface, `Samples ${clicks}`);
      } else if (scene === "labels") {
        heading(surface, "Monitor");
        for (let i = 0; i < 12; i++) {
          text(surface, `Channel ${i} · ${frame + i} Hz`);
        }
      } else if (scene === "buttons") {
        for (let i = 0; i < 4; i++) {
          row(surface, 0, 8, () => {
            for (let j = 0; j < 4; j++) {
              const id = 4 * i + j;
              button(surface, `track${id}`, id === frame % 16 ? "Stop" : "Play");
            }
          });
        }
      } else if (scene === "sliders") {
        for (let i = 0; i < 6; i++) {
          slider(surface, `gain${i}`, `Gain ${i}`, (frame * 7 + i * 13) % 101, 0, 100);
        }
      } else if (scene === "fields") {
        heading(surface, "Session");
        input(surface, "name", "Name", `Take ${frame}`);
        textarea(
          surface,
          "notes",
          "Notes",
          `Audio log\nRecorded ${frame} samples.`,
          96
        );
      } else if (scene === "short" || scene === "long" || scene === "theme") {
        const count = scene === "long" ? 256 : 32;
        const values: number[] = [];
        for (let i = 0; i < count; i++) {
          values.push(((i + frame) * 17) % 101);
        }
        if (scene === "theme") {
          heading(surface, "Recording");
          slider(surface, "gain", "Gain", 50, 0, 100);
          button(surface, "record", "Record");
        }
        lineChart(surface, "signal", "Signal", values, 200);
      } else {
        throw new Error(`Unknown CUI workload ${scene}`);
      }
    });
    frame++;
  }

  return {
    surface,
    element: view(surface, draw, () => scene === "theme" && frame % 2 === 1),
    count: () => clicks
  };
}
