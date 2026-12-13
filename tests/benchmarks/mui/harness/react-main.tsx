// React mount harness. The runner rewrites the two import specifiers per app
// before bundling; no other line of this file changes.
import { createRoot } from "__RUNTIME__";
import { App } from "__APP__";

const container = document.getElementById("root");
if (!container) {
  throw new Error("missing #root");
}
createRoot(container).render(<App />);
