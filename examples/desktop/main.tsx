import { createRoot, useEffect, useRef, useState } from "../../modules/react";
import { systemTheme } from "../../modules/mui/system";
import { Button } from "../../modules/mui/material";
import {
  closeDirectory,
  openDirectory,
  refreshDirectory,
  tickDirectory,
  type Directory
} from "../../modules/namespace/directory";
import { filesystem, type FileEntry } from "../../modules/namespace/filesystem";
import "./screen.css";

const appearance = systemTheme();

// Keep the mutable subscription out of render. Publish only the rows the
// example can show. Each page and watch event is owned by the ZX model.
function useDirectory(path: string, hidden: boolean) {
  const subscription = useRef<Directory | null>(null);
  const [rows, setRows] = useState<FileEntry[]>([]);
  const [status, setStatus] = useState("Opening folder…");

  function publish(folder: Directory) {
    setRows(folder.entries.slice(0, 8));
    const count = folder.entries.length;
    const summary = count > 8 ? `First 8 of ${count} items` : `${count} items`;
    setStatus(
      folder.error || folder.watchError || (folder.loading ? "Loading…" : summary)
    );
  }

  useEffect(() => {
    const support = filesystem({ action: "capabilities" });
    const folder = openDirectory(path, { hidden, watch: support.ok && support.watch });
    subscription.current = folder;
    publish(folder);
    return () => {
      closeDirectory(folder);
      subscription.current = null;
    };
  }, [path, hidden]);

  function advance(time: number) {
    const themed = appearance.frame(time);
    const folder = subscription.current;
    if (folder && tickDirectory(folder, time)) {
      publish(folder);
      return true;
    }
    return themed;
  }

  function refresh() {
    const folder = subscription.current;
    if (folder) {
      refreshDirectory(folder);
      publish(folder);
    }
  }

  return { rows, status, advance, refresh };
}

function App() {
  const [hidden, setHidden] = useState(false);
  const folder = useDirectory("/", hidden);
  return (
    <main
      className={appearance.className() + " folder"}
      style={appearance.style()}
      onFrame={folder.advance}
    >
      <h1>Folder</h1>
      <div className="folder-actions">
        <Button variant="outlined" onClick={folder.refresh}>
          Refresh
        </Button>
        <Button variant="text" onClick={() => setHidden(!hidden)}>
          {hidden ? "Hide hidden" : "Show hidden"}
        </Button>
      </div>
      <p role="status">{folder.status}</p>
      {folder.rows.map((entry: { name: string }) => (
        <p key={entry.name}>{entry.name}</p>
      ))}
    </main>
  );
}

const render = createRoot(App);
export default (
  <window title="Folder" w={480} h={440}>
    {render()}
  </window>
);
