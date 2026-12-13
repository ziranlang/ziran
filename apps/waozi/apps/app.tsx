import { signal, viewport } from "ziran";
import { launchableApps, launchApp } from "ziran/app/installed";
import {
  languageCodes,
  languageDirections,
  systemLanguage
} from "ziran/i18n/languages";
import { systemTheme } from "ziran/mui/system";
import { Apps } from "./launcher";
import { artwork, companionIcons } from "./artwork";
import type { Resource } from "ziran";
import entity from "./assets/entity.png";
import type { AppEntry } from "./catalog";
import { t } from "./locale";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/surfaces.css";
import "ziran/mui/platform.css";

const appearance = systemTheme();
const prefix = "xyz.waozi.";
const icons: Record<string, Resource> = { ...companionIcons, entity };
const companions = Object.keys(icons);
const items = signal<AppEntry[]>([]);
const grid = signal(true);
const query = signal("");
const locale = Math.max(0, languageCodes.indexOf(systemLanguage()));
const text = (key: string) => t(locale, "apps_" + key);
let lastFrame = -1;

function discover() {
  const result = launchableApps(companions.map((id) => prefix + id));
  const available: AppEntry[] = [];
  if (result !== undefined) {
    for (const entry of result) {
      for (const id of companions) {
        if (entry.packageName === prefix + id) {
          available.push({ id, name: entry.label });
        }
      }
    }
  }
  items.value = available;
}

function Home() {
  const width = Math.max(1, Math.min(840, viewport().width - 32));
  return (
    <main
      className={appearance.className()}
      style={
        appearance.style() +
        ";display:flex;flex-direction:column;min-height:100vh;padding:20px 0"
      }
      lang={languageCodes[locale]}
      dir={languageDirections[locale]}
      onFrame={(time) => {
        const theme = appearance.frame(time);
        const resumed = lastFrame < 0 || time - lastFrame > 1000;
        lastFrame = time;
        if (resumed) {
          discover();
        }
        return theme || resumed;
      }}
    >
      <Apps
        prefix="apps-"
        items={items.value}
        width={width}
        columns={width >= 510 ? 3 : width < 275 ? 1 : 2}
        grid={grid.value}
        changeLayout={(value) => {
          grid.value = value;
        }}
        labels={{
          title: text("launcher_title"),
          find: text("search"),
          clear: text("clear_search"),
          list: text("list_view"),
          grid: text("grid_view"),
          pinned: text("favorites"),
          more: text("more"),
          empty: text("no_results")
        }}
        query={query.value}
        search={(value) => {
          query.value = value;
        }}
        icon={(id) => artwork(icons[id], grid.value ? 62 : 44)}
        open={(id) => {
          if (!launchApp(prefix + id)) {
            discover();
          }
        }}
      />
    </main>
  );
}

export default (
  <window
    title="Apps"
    w={540}
    h={720}
    bg={
      appearance.result.value.state === "ready"
        ? appearance.result.value.theme.colors.window
        : undefined
    }
  >
    {Home()}
  </window>
);
