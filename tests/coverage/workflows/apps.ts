import { strict as assert } from "node:assert";
import fs from "node:fs";
import path from "node:path";
import { buildSync } from "esbuild";
import { compileWeb, root } from "../components/browser.ts";

export const apps = {
  poll: {
    file: "examples/react/main.tsx",
    entry: "App",
    style: "examples/react/brew.css"
  },
  gallery: {
    file: "examples/material-gallery/showcase.tsx",
    entry: "Showcase",
    style: "examples/material-gallery/showcase.css"
  },
  dialog: { file: "examples/material-gallery/feedback.tsx", entry: "DialogWindow" },
  archive: { file: "examples/material-gallery/feedback.tsx", entry: "SnackbarMessage" },
  checks: { file: "examples/material-gallery/inputs.tsx", entry: "Checkboxes" },
  shell: { file: "tests/benchmarks/mui/app-shell.tsx", entry: "App" },
  form: { file: "tests/benchmarks/mui/app-form.tsx", entry: "App" },
  profile: { file: "tests/coverage/workflows/profile.tsx", entry: "Profile" }
};
export type App = keyof typeof apps;

function source(app: App) {
  const info = apps[app];
  const css = "style" in info ? info.style : undefined;
  // Both pages get the stylesheet from here, not through the example's import.
  const original = fs
    .readFileSync(path.join(root, info.file), "utf8")
    .replace(css ? `import "./${path.basename(css)}";\n` : "", "");
  return { original, css, entry: info.entry };
}

// Only adapt the imports and host root. The poll already has a ZX window and
// uses the ZX component identity wrapper, which React DOM supplies implicitly.
export function reference(app: App) {
  const { original, css, entry } = source(app);
  let body = original
    .replace('from "ziran/react"', 'from "react"')
    .replace('from "ziran/mui/material"', 'from "@mui/material"');
  if (app === "poll") {
    const end = body.indexOf("const render = createRoot(App);");
    assert(
      end > 0 &&
        body.includes('import { component, createRoot, useState } from "react";')
    );
    body = body
      .slice(0, end)
      .replace(
        'import { component, createRoot, useState } from "react";',
        'import { useState } from "react";\nconst component = (view) => view;'
      );
  }
  assert(body.includes('from "react"') && body.includes('from "@mui/material"'));
  const result = buildSync({
    stdin: {
      contents: `import { createRoot } from "react-dom/client";
      ${body}
      createRoot(document.getElementById("root")).render(<${entry} />);`,
      loader: "tsx",
      resolveDir: root
    },
    bundle: true,
    write: false,
    jsx: "automatic",
    define: { "process.env.NODE_ENV": '"production"' }
  });
  const style = css ? fs.readFileSync(path.join(root, css), "utf8") : "";
  const html = `<!doctype html><meta charset="utf-8"><style>${style}</style><main id="root" class="mui${app === "poll" ? " brew" : ""}"></main><script src="reference.js"></script>`;
  return { html, script: Buffer.from(result.outputFiles[0].contents) };
}

export function ziran(app: App, dir: string) {
  let input = path.join(root, apps[app].file);
  if (app !== "poll") {
    const { original, css, entry } = source(app);
    const relative = (file: string) =>
      JSON.stringify(path.relative(dir, path.join(root, file)));
    const react = relative("modules/react");
    const material = relative("modules/mui/material");
    const body = original
      .replace(/from "(?:ziran\/)?react"/, `from ${react}`)
      .replace(/from "(?:ziran\/|@)mui\/material"/, `from ${material}`);
    assert(body.includes(`from ${react}`) && body.includes(`from ${material}`));
    fs.writeFileSync(path.join(dir, "app.tsx"), body);
    input = path.join(dir, "main.tsx");
    fs.writeFileSync(
      input,
      `import { createRoot } from ${react};
      import { ${entry} } from "./app";
      ${css ? `import ${relative(css)};` : ""}
      const render = createRoot(${entry});
      export default <window title="${entry}"><main className="mui">{render()}</main></window>;`
    );
  }
  compileWeb(input, dir, process.env);
}
