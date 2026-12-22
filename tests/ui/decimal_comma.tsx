import { bounds, native, signal } from "ziran";

const report = native("test.report") as (name: string, value: unknown) => void;
const frames = signal(0);

function frame(): boolean {
  frames.value++;
  if (frames.value === 4) {
    for (const id of ["plain", "unit", "pixels"]) {
      report(id, bounds(id)!.height);
    }
  }
  return true;
}

export default (
  <window title="Decimal comma" w={320} h={240}>
    <main onFrame={frame}>
      <div id="plain" style="font-size:20px;line-height:1.5">
        Line {frames.value}
      </div>
      <div id="unit" style="font-size:20px;line-height:1.5;height:2lh">
        Two lines
      </div>
      <div id="pixels" style="height:22.5px;padding-top:1.5em;font-size:1e1px">
        Units
      </div>
      <meter aria-label="Level" min={0} max={10} value={2.5} />
      <div
        role="progressbar"
        aria-label="Progress"
        aria-valuemin="0.5"
        aria-valuemax="9.5"
        aria-valuenow="1.25"
      />
    </main>
  </window>
);
