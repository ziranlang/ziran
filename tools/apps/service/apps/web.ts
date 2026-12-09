// The browser provider of the reserved `apps` service binding.
//
// Web builds attach this reserved provider to `service("apps")`. It is
// a thin adapter over the shared installed-application store in
// src/platform/web/installed.ts: esbuild bundles one copy of the store and
// the ZX runtime into every service bundle, and all copies share the
// origin's Cache Storage store and its "ziran-apps" BroadcastChannel. The
// snapshot is loaded at module evaluation, so the first call of the page
// already resolves the current installations.
import {
  activateInstalledApps,
  appsServiceCall,
  disposeInstalledApps
} from "../../../../src/platform/web/installed";

export {
  appsServiceCall,
  attachMountedApp,
  installBrowserApp,
  installedApps,
  refreshInstalledApps
} from "../../../../src/platform/web/installed";

await activateInstalledApps();

export function prepare() {
  return {
    call: (request: string) => appsServiceCall(request),
    dispose: disposeInstalledApps
  };
}
