import * as terminal from "ziran/process/console";
import * as tui from "ziran/terminal/tui";

// A checklist that runs inside a terminal: ./ziran run examples/terminal-list/main.ts
const items = [
  { text: "Water the plants", done: true },
  { text: "写一封信 (write a letter)", done: false },
  { text: "Fix the kitchen light", done: false }
];
let chosen = 1,
  entry = "";

function draw(screen: number, columns: number, rows: number): void {
  const left = items.filter((item) => !item.done).length,
    room = rows - 4,
    first = Math.max(0, chosen - room + 1);
  tui.clear(screen);
  tui.box(screen, 0, 0, columns, rows - 1, "round", { color: 8 });
  tui.put(screen, 2, 0, ` ${left} to do `, { bold: true, color: 6 });
  for (let row = 0; row < room && first + row < items.length; row++) {
    const item = items[first + row],
      style = { reverse: first + row === chosen, dim: item.done, strike: item.done };
    tui.fill(screen, 1, row + 1, columns - 2, 1, " ", {
      reverse: first + row === chosen
    });
    tui.put(screen, 2, row + 1, item.done ? "✓" : "·", { ...style, strike: false });
    tui.put(screen, 4, row + 1, tui.cut(item.text, Math.max(1, columns - 6)), style);
  }
  const at = tui.put(screen, 2, rows - 3, "+ ", { color: 2 }),
    end = tui.put(screen, at, rows - 3, entry, null, columns - 6);
  tui.cursor(screen, end, rows - 3);
  tui.put(
    screen,
    1,
    rows - 1,
    "Enter adds or checks  ↑↓ move  Del removes  Esc quits",
    { dim: true }
  );
}

function change(event: tui.InputEvent): boolean {
  if (event.key === "escape" || (event.ctrl && event.key === "c")) {
    return false;
  }
  if (event.key === "up") {
    chosen = Math.max(0, chosen - 1);
  } else if (event.key === "down") {
    chosen = Math.min(items.length - 1, chosen + 1);
  } else if (event.key === "delete" && items.length) {
    items.splice(chosen, 1);
    chosen = Math.max(0, Math.min(chosen, items.length - 1));
  } else if (event.key === "backspace") {
    entry = Array.from(entry).slice(0, -1).join("");
  } else if (event.key === "enter" && entry) {
    chosen = items.push({ text: entry, done: false }) - 1;
    entry = "";
  } else if (event.key === "enter" && items.length) {
    items[chosen].done = !items[chosen].done;
  } else if (event.key === "press" && event.y > 0 && event.y <= items.length) {
    chosen = event.y - 1;
  } else {
    entry += event.text.replace(/\s+/g, " ");
  }
  return true;
}

if (terminal.open(tui.leave())) {
  let area = terminal.size() ?? { columns: 80, rows: 24 },
    open = true;
  const screen = tui.createScreen(area.columns, area.rows),
    input = tui.createInput();
  terminal.write(tui.enter(true));
  while (open) {
    draw(screen, area.columns, area.rows);
    terminal.write(tui.frame(screen));
    const text = terminal.read(100);
    if (text === null) {
      break;
    }
    // After a pause, a lone Escape is the key and not the start of another one.
    for (const event of text ? tui.read(input, text) : tui.flush(input)) {
      open = open && change(event);
    }
    const now = terminal.size() ?? area;
    if (now.columns !== area.columns || now.rows !== area.rows) {
      area = now;
      tui.resize(screen, area.columns, area.rows);
    }
  }
  terminal.close();
  console.log(
    items.map((item) => `${item.done ? "[x]" : "[ ]"} ${item.text}`).join("\n")
  );
} else {
  console.log("This example needs a terminal.");
}
