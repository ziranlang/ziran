import { Terminal, unicode15 } from "../../modules/terminal/xterm";

const terminal = new Terminal({
  allowProposedApi: true,
  cols: 34,
  rows: 9,
  scrollback: 80,
  fontSize: 14,
  theme: { foreground: "#dfebe8", background: "#101e25", cursor: "#78e8bb" }
});
terminal.unicode.register(unicode15);
terminal.unicode.activeVersion = unicode15.version;

const prompt = "\x1b[1;38;2;120;232;187mzx > \x1b[0m";
const button =
  "background:#25404b;color:#e3f5ef;border:0;border-radius:7px;padding:9px 14px;font:600 14px system-ui";

function reset() {
  terminal.reset();
  terminal.writeln("\x1b[1mTerminal lab\x1b[0m");
  terminal.writeln("Type here. Enter starts a line.");
  terminal.write(prompt);
}

function colors() {
  terminal.writeln("\r\n\x1b[91mRed  \x1b[92mGreen  \x1b[94mBlue  \x1b[93mGold\x1b[0m");
  terminal.write(prompt);
}

function history() {
  terminal.writeln("");
  for (let i = 1; i <= 18; i++) {
    terminal.writeln("History line " + i);
  }
  terminal.write(prompt);
}

terminal.onData((key: string) => {
  if (key === "\r") {
    terminal.write("\r\n" + prompt);
  } else if (key === "\x7f" || key === "\b") {
    if (terminal.buffer.active.cursorX > 5) {
      terminal.write("\b \b");
    }
  } else if (key.charCodeAt(0) >= 32) {
    terminal.write(key);
  }
});
reset();
const screen = terminal.open();
export default (
  <window title="Terminal lab" w={520} h={278}>
    <section style="background:#101e25;padding:16px;box-sizing:border-box;min-height:100%">
      <div style="display:flex;gap:8px;margin-bottom:16px">
        <button id="xterm-colors" style={button} onClick={colors}>
          Colors
        </button>
        <button id="xterm-history" style={button} onClick={history}>
          History
        </button>
        <button id="xterm-reset" style={button} onClick={reset}>
          Reset
        </button>
      </div>
      {screen}
    </section>
  </window>
);
