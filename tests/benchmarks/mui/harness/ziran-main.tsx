// Ziran mount harness. The runner rewrites the two import specifiers per app
// before compiling; no other line of this file changes.
import { createRoot } from "__RUNTIME__";
import { App } from "__APP__";

const render = createRoot(App);
export default (
  <window>
    <main id="root" className="mui">
      {render()}
    </main>
  </window>
);
