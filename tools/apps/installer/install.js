// Installer page for the browser installed-application store: one document
// of the origin that installs revisions, lists the resolved installations
// and reports the same shared store every consumer page reads. The install
// API mirrors tools/install-app: install(metadata, base64Artifact, base64Service) validates
// the record and bytes, applies the downgrade and conflict rules and flips
// the current pointer only after the artifact bytes are durable.
import {
  installBrowserApp,
  installLiveBrowserApp,
  installedApps,
  refreshInstalledApps
} from "../../../src/platform/web/installed";

await refreshInstalledApps();

function render() {
  const target = document.getElementById("apps");
  if (!target) {
    return;
  }
  const lines = installedApps().map(
    (app) =>
      app.id + " api " + app.api + " sequence " + app.sequence + " sha256 " + app.sha256
  );
  if (lines.length === 0) {
    target.textContent = "(no installations)";
    return;
  }
  target.textContent = "";
  for (const line of lines) {
    const item = document.createElement("div");
    item.textContent = line;
    target.append(item);
  }
}

async function installFrom(directory) {
  const record = await installLiveBrowserApp(directory);
  render();
  return record;
}

window.zxApps = {
  install: async (metadata, base64, base64Service) => {
    const record = await installBrowserApp(metadata, base64, base64Service);
    render();
    return record;
  },
  installFrom,
  list: () => installedApps()
};

const form = document.getElementById("install-form");
form.addEventListener("submit", async (event) => {
  event.preventDefault();
  const input = document.getElementById("app-directory");
  const status = document.getElementById("status");
  const button = form.querySelector("button");
  const directory = input.value.trim();
  button.disabled = true;
  status.textContent = "Installing…";
  try {
    const app = await installFrom(directory);
    const link = document.createElement("a");
    link.href = new URL(directory, location.href).href;
    link.textContent = `Open ${app.id}`;
    status.replaceChildren(link);
  } catch (error) {
    status.textContent = error instanceof Error ? error.message : "Installation failed";
  } finally {
    button.disabled = false;
  }
});

render();
