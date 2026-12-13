import { createRoot, useEffect, useMemo, useState } from "../../modules/react";
import { Button } from "../../modules/mui/material";
import { systemTheme } from "../../modules/mui/system";
import { TerminalView, type TerminalSession } from "../../modules/terminal/view";
import {
  capabilities,
  create,
  dispose,
  find,
  open,
  profile
} from "../../modules/terminal/terminal";
import "./screen.css";

const appearance = systemTheme();

function Shell() {
  const [session, setSession] = useState<TerminalSession | null>(null);
  const [query, setQuery] = useState("");
  const [status, setStatus] = useState("Opening shell…");

  useEffect(() => {
    const support = capabilities();
    if (!support.pty || !support.drawing) {
      setStatus(support.reason);
      return;
    }
    const pool = create();
    const id = open(pool, "/bin/sh", "/tmp", "", 5000);
    if (
      !id ||
      !profile(pool, id, {
        font: "monospace",
        size: 16,
        history: 5000,
        foreground: 0xf2f2f2,
        background: 0x17191c,
        cursor: 0xffffff,
        selectionForeground: 0xffffff,
        selectionBackground: 0x335577,
        cursorShape: 1,
        allowBold: true
      })
    ) {
      dispose(pool);
      setStatus("Could not open the shell.");
      return;
    }
    setSession({ pool, id } as TerminalSession);
    setStatus("Shell ready");
    return () => dispose(pool);
  }, []);

  // Retain the view and its frame callbacks while the search text changes.
  const output = useMemo(
    () => (
      <TerminalView
        id="shell-output"
        session={session}
        style="position:relative;overflow:hidden;flex:1;min-height:0"
        aria-label="Shell output"
        onExit={(code) => setStatus(`Exited (${code})`)}
      />
    ),
    [session]
  );

  function findNext() {
    if (session && query) {
      const found = find(session.pool, session.id, query, 1);
      setStatus(found ? "Match selected" : "No match");
    }
  }

  return (
    <main
      className={appearance.className() + " shell"}
      style={appearance.style()}
      onFrame={appearance.frame}
    >
      <div className="search">
        <input
          aria-label="Find terminal text"
          placeholder="Find terminal text"
          value={query}
          onInput={setQuery}
          disabled={!session}
          onKeyDown={(event) => {
            if (event.key === "Enter") {
              findNext();
              return true;
            }
            return false;
          }}
        />
        <Button variant="outlined" disabled={!session || !query} onClick={findNext}>
          Find
        </Button>
      </div>
      <p role="status">{status}</p>
      {output}
    </main>
  );
}

const render = createRoot(Shell);
export default (
  <window title="Shell" w={760} h={480}>
    {render()}
  </window>
);
