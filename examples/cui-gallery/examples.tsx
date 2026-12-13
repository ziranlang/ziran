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
} from "../../modules/cui/cui";

export function Wave(dark: () => boolean) {
  const chart = create("wave");
  let cycles = 2.5;
  let previous = 0;
  const samples: number[] = [];

  function draw() {
    column(chart, 16, 10, () => {
      if (cycles !== previous) {
        for (let i = 0; i <= 120; i++) {
          samples[i] = Math.sin((i / 120) * cycles * Math.PI * 2);
        }
        previous = cycles;
      }
      lineChart(chart, "signal", "Sine wave", samples, 136);
      cycles = slider(chart, "cycles", "Cycles", cycles, 1, 6);
    });
  }

  return <main style="height:220px">{view(chart, draw, dark)}</main>;
}

export function Counters(dark: () => boolean) {
  const left = create("left");
  const right = create("right");
  let a = 0;
  let b = 0;

  function drawLeft() {
    column(left, 12, 10, () => {
      if (button(left, "add", "Add")) {
        a++;
      }
      text(left, `Left: ${a}`);
    });
  }

  function drawRight() {
    column(right, 12, 10, () => {
      if (button(right, "add", "Add")) {
        b++;
      }
      text(right, `Right: ${b}`);
    });
  }

  return (
    <main style="display:flex;gap:10px;height:104px">
      {view(left, drawLeft, dark)}
      {view(right, drawRight, dark)}
    </main>
  );
}

export function Appearance(dark: () => boolean) {
  const panel = create("appearance");
  let inverted = false;

  function draw() {
    column(panel, 20, 12, () => {
      heading(panel, "Appearance");
      if (button(panel, "switch", "Invert colors")) {
        inverted = !inverted;
      }
      text(panel, dark() !== inverted ? "Dark mode" : "Light mode");
    });
  }

  return (
    <main style="height:164px">{view(panel, draw, () => dark() !== inverted)}</main>
  );
}

export function Stack(dark: () => boolean) {
  const panel = create("spacing");
  let gap = 12;

  function draw() {
    column(panel, 16, gap, () => {
      heading(panel, "Spacing");
      gap = slider(panel, "gap", "Gap", gap, 0, 28);
      text(panel, `${Math.round(gap)} points between items`);
    });
  }

  return <main style="height:192px">{view(panel, draw, dark)}</main>;
}

export function Toolbar(dark: () => boolean) {
  const panel = create("toolbar");
  let align = "Left";

  function draw() {
    column(panel, 16, 12, () => {
      heading(panel, "Alignment");
      row(panel, 0, 8, () => {
        if (button(panel, "left", "Left")) {
          align = "Left";
        }
        if (button(panel, "center", "Center")) {
          align = "Center";
        }
        if (button(panel, "right", "Right")) {
          align = "Right";
        }
        if (button(panel, "justify", "Justify")) {
          align = "Justify";
        }
      });
      text(panel, `Selected: ${align}`);
    });
  }

  return <main style="height:190px">{view(panel, draw, dark)}</main>;
}

export function Title(dark: () => boolean) {
  const panel = create("title");
  let title = "Field notes";

  function draw() {
    column(panel, 16, 14, () => {
      title = input(panel, "name", "Notebook title", title);
      heading(panel, title || "Untitled");
    });
  }

  return <main style="height:172px">{view(panel, draw, dark)}</main>;
}

export function Tally(dark: () => boolean) {
  const panel = create("tally");
  let count = 0;

  function draw() {
    column(panel, 20, 12, () => {
      heading(panel, "Applause");
      if (button(panel, "clap", "Clap")) {
        count++;
      }
      text(panel, count === 1 ? "1 clap" : `${count} claps`);
    });
  }

  return <main style="height:164px">{view(panel, draw, dark)}</main>;
}

export function Notebook(dark: () => boolean) {
  const panel = create("notebook");
  let notes = "";

  function draw() {
    column(panel, 16, 10, () => {
      heading(panel, "Field notes");
      notes = textarea(panel, "notes", "What did you notice?", notes, 112);
      const lines = notes.split("\n").length;
      text(panel, lines === 1 ? "1 line" : `${lines} lines`);
    });
  }

  return <main style="height:232px">{view(panel, draw, dark)}</main>;
}

export function Tempo(dark: () => boolean) {
  const panel = create("tempo");
  let bpm = 96;

  function draw() {
    column(panel, 18, 12, () => {
      heading(panel, `${Math.round(bpm)} BPM`);
      bpm = slider(panel, "tempo", "Tempo", bpm, 40, 200);
      text(panel, `${Math.round(60000 / bpm)} ms per beat`);
    });
  }

  return <main style="height:164px">{view(panel, draw, dark)}</main>;
}

export function Confirmation(dark: () => boolean) {
  const panel = create("confirmation");
  let open = false;
  let count = 3;

  function draw() {
    column(panel, 16, 12, () => {
      heading(panel, `Drafts: ${count}`);
      row(panel, 0, 8, () => {
        if (button(panel, "new", "New draft")) {
          count++;
        }
        if (button(panel, "clear", "Clear all")) {
          open = true;
        }
      });
      open = dialog(panel, "Clear drafts?", open, () => {
        if (button(panel, "confirm", "Confirm")) {
          count = 0;
          return false;
        }
        return true;
      });
    });
  }

  return <main style="height:260px">{view(panel, draw, dark)}</main>;
}

export function Sampler(dark: () => boolean) {
  const panel = create("sampler");
  let level = 65;
  let name = "";
  let history = [22, 32, 29, 56, 51, 72, 61, 74, 46, 53, 32, 45];
  let open = false;

  function draw() {
    column(panel, 16, 10, () => {
      heading(panel, "Sampler");
      name = input(panel, "name", "Series name", name);
      lineChart(panel, "plot", name || "Levels", history, 158);
      level = slider(panel, "level", "Level", level, 0, 100);
      row(panel, 0, 8, () => {
        if (button(panel, "record", "Record")) {
          history = history.slice(-23);
          history.push(Math.round(level));
        }
        if (button(panel, "clear", "Clear")) {
          open = true;
        }
      });
      text(panel, `${history.length} of 24 samples`);
      open = dialog(panel, "Clear samples?", open, () => {
        if (button(panel, "confirm", "Confirm")) {
          history = [];
          return false;
        }
        return true;
      });
    });
  }

  return <main style="height:436px">{view(panel, draw, dark)}</main>;
}
