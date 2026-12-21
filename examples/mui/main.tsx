import { signal } from "ziran";
import { Dialog } from "ziran/ui/dialog";
import { createTheme } from "ziran/mui/theme";
import { Checkbox } from "ziran/mui/checkbox";
import { RadioGroup } from "ziran/mui/radio-group";
import { Switch } from "ziran/mui/switch";
import { LinearProgress } from "ziran/mui/linear-progress";
import { CircularProgress } from "ziran/mui/circular-progress";
import { Accordion } from "ziran/mui/accordion";
import { Slider } from "ziran/mui/slider";
import { Menu } from "ziran/mui/menu";
import { Tabs, TabPanel } from "ziran/mui/tabs";
import "ziran/mui/palette.css";
import "ziran/mui/foundation.css";
import "ziran/mui/typography.css";
import "ziran/mui/controls.css";
import "ziran/mui/selection.css";
import "ziran/mui/surfaces.css";
import "ziran/mui/navigation.css";
import "ziran/mui/layout.css";
import "ziran/mui/progress.css";
import "ziran/mui/accordion.css";
import "ziran/mui/platform.css";
import "./showcase.css";

const dark = signal(false);
const compact = signal(false);
const name = signal("");
const checked = signal(true);
const inputChecked = signal(true);
const choice = signal("first");
const switched = signal(false);
const firstTask = signal(true),
  secondTask = signal(false),
  delivery = signal("daily");
const branded = signal(false);
const progress = signal(37.5);
const loading = signal(false);
const expanded = signal(false);
const volume = signal("37.5");
const volumeCommit = signal("37.5");
const tab = signal("first");
const menuOpen = signal(false),
  menuChoice = signal("None");
const dialogOpen = signal(false),
  dialogSaved = signal(false),
  dialogNotify = signal(false);
const brand = createTheme({
  palette: { primary: "#006c4c" },
  spacing: 6,
  radius: 6,
  typography: { h4: { size: 32, weight: 500 } }
})!;

export function Screen() {
  return (
    <main
      id="mui-showcase"
      style={branded.value ? brand.style : ""}
      className={`mui showcase ${dark.value ? "mui-dark" : "mui-light"} ${compact.value ? "mui-compact" : ""}`}
    >
      <header className="mui-toolbar">
        <h1 className="mui-h5">Material UI</h1>
        <div className="mui-grow" />
        <button
          id="theme-toggle"
          className="mui-outlined"
          onClick={() => {
            dark.value = !dark.value;
          }}
        >
          {dark.value ? "Light" : "Dark"}
        </button>
        <button
          id="density-toggle"
          className="mui-text"
          onClick={() => {
            compact.value = !compact.value;
          }}
        >
          Density
        </button>
      </header>
      <section className="mui-stack demo-section demo-lead">
        <div className="demo-intro">
          <p className="mui-body2">Buttons and color</p>
          <h2 className="mui-h4">Actions</h2>
        </div>
        <div className="mui-responsive">
          <button id="mui-primary" className="mui-filled">
            Primary
          </button>
          <button className="mui-filled mui-secondary">Secondary</button>
          <button className="mui-outlined">Outlined</button>
          <button className="mui-text">Text</button>
          <button className="mui-tonal">Tonal</button>
          <button id="mui-disabled" className="mui-filled" disabled>
            Disabled
          </button>
        </div>
        <div className="mui-responsive">
          <button
            id="brand-toggle"
            className="mui-text"
            onClick={() => {
              branded.value = !branded.value;
            }}
          >
            Brand
          </button>
          <button className="mui-filled mui-success">Success</button>
          <button className="mui-filled mui-info">Info</button>
          <button className="mui-filled mui-warning">Warning</button>
          <button className="mui-filled mui-error">Error</button>
        </div>
      </section>
      <section className="mui-card mui-stack demo-section">
        <h2 className="mui-h6">Menu</h2>
        <Menu
          id="mui-actions"
          label={() => "Actions"}
          open={() => menuOpen.value}
          onOpenChange={(value) => {
            menuOpen.value = value;
          }}
          items={() => [
            { id: "edit", label: "Edit" },
            { id: "copy", label: "Copy" },
            { id: "separator", label: "", kind: "separator" },
            { id: "unavailable", label: "Unavailable", disabled: true },
            { id: "archive", label: "Archive" }
          ]}
          onSelect={(value) => {
            menuChoice.value = value;
          }}
        />
        <p
          id="mui-menu-choice"
          className="mui-body2"
        >{`Selected: ${menuChoice.value}`}</p>
      </section>
      <section className="mui-responsive demo-section">
        <div className="mui-card mui-grow">
          <h2 className="mui-h6">Text fields</h2>
          <div className="mui-form-control">
            <label id="mui-name-label" for="mui-name">
              Name
            </label>
            <input
              id="mui-name"
              className="mui-full-width"
              value={name.value}
              onInput={(value: string) => {
                name.value = value;
              }}
              placeholder="Your name"
            />
            <p className="mui-helper">Controlled input with keyboard focus</p>
          </div>
          <label for="mui-invalid">Error state</label>
          <input
            id="mui-invalid"
            className="mui-full-width mui-field-error"
            aria-invalid="true"
            value="Invalid value"
          />
          <p className="mui-helper mui-helper-error">Check this value</p>
          <label for="mui-disabled-input">Disabled</label>
          <input
            id="mui-disabled-input"
            className="mui-full-width"
            value="Unavailable"
            disabled
          />
        </div>
        <div id="mui-elevated" className="mui-card mui-elevation-8 mui-grow">
          <h2 className="mui-h6">Surfaces</h2>
          <p className="mui-body1">
            Rounded cards, layered shadows and semantic color.
          </p>
          <div className="mui-divider" />
          <p className="mui-chip mui-success">Saved</p>
          <p className="mui-alert mui-info">Information follows the current palette.</p>
          <p className="mui-alert mui-warning">Warning with readable contrast.</p>
          <p className="mui-alert mui-error">Error with readable contrast.</p>
        </div>
      </section>
      <section className="mui-card demo-section">
        <h2 className="mui-h6">Typography</h2>
        <p id="mui-type" className="mui-h4">
          A clear type hierarchy
        </p>
        <p className="mui-subtitle1">Subtitle · 16px</p>
        <p className="mui-body1">Body · 16px with 1.5 line height</p>
        <p className="mui-body2 mui-text-secondary">Secondary body · 14px</p>
        <p className="mui-caption">Caption · 12px</p>
      </section>
      <section className="mui mui-dark mui-card demo-section">
        <h2 className="mui-h6">An independent theme scope</h2>
        <p className="mui-body2">Nested dark theme with its own colors and controls.</p>
        <button id="mui-nested" className="mui-filled">
          Dark action
        </button>
      </section>
      <section className="mui-card mui-stack demo-section">
        <h2 className="mui-h6">Selection controls</h2>
        <div className="mui-row">
          <input
            id="mui-checkbox"
            type="checkbox"
            checked={checked.value}
            data-input-checked={inputChecked.value ? "true" : "false"}
            aria-label="Notifications"
            onInput={(value: boolean) => {
              inputChecked.value = value;
            }}
            onChange={(value: boolean) => {
              checked.value = value;
            }}
          />
          <label id="mui-checkbox-label" for="mui-checkbox" className="mui-body2">
            Notifications
          </label>
          <input
            id="mui-disabled-check"
            type="checkbox"
            checked
            disabled
            aria-label="Disabled checkbox"
          />
          <Switch
            id="mui-switch"
            label={() => "Automatic sync"}
            checked={() => switched.value}
            onChange={(value: boolean) => {
              switched.value = value;
            }}
          />
        </div>
        <div className="mui-row">
          <input
            id="mui-uncontrolled"
            type="checkbox"
            defaultChecked
            aria-label="Uncontrolled choice"
          />
          <label for="mui-uncontrolled">Uncontrolled</label>
        </div>
        <div className="mui-row">
          <input
            id="mui-radio-first"
            type="radio"
            name="choice"
            checked={choice.value === "first"}
            aria-label="First option"
            onChange={() => {
              choice.value = "first";
            }}
          />
          <p>First</p>
          <input
            id="mui-radio-second"
            type="radio"
            name="choice"
            checked={choice.value === "second"}
            aria-label="Second option"
            onChange={() => {
              choice.value = "second";
            }}
          />
          <p>Second</p>
        </div>
        <Tabs
          id="mui-preview"
          label={() => "Preview"}
          value={() => tab.value}
          items={() => [
            { id: "first", label: "First" },
            { id: "unavailable", label: "Unavailable", disabled: true },
            { id: "second", label: "Second" }
          ]}
          onChange={(value) => {
            tab.value = value;
          }}
        />
        <TabPanel tabs="mui-preview" value="first" selected={() => tab.value}>
          <p>First preview</p>
        </TabPanel>
        <TabPanel tabs="mui-preview" value="second" selected={() => tab.value}>
          <p>Second preview</p>
        </TabPanel>
        <div className="mui-stack">
          <Checkbox
            id="mui-select-all"
            label={() => "All tasks"}
            checked={() => firstTask.value && secondTask.value}
            indeterminate={() => firstTask.value !== secondTask.value}
            onChange={(value) => {
              firstTask.value = value;
              secondTask.value = value;
            }}
          />
          <Checkbox
            id="mui-task-first"
            label={() => "First task"}
            checked={() => firstTask.value}
            onChange={(value) => {
              firstTask.value = value;
            }}
          />
          <Checkbox
            id="mui-task-second"
            label={() => "Second task"}
            checked={() => secondTask.value}
            onChange={(value) => {
              secondTask.value = value;
            }}
          />
          <RadioGroup
            id="mui-delivery"
            label={() => "Delivery frequency"}
            row
            value={() => delivery.value}
            items={() => [
              { id: "daily", label: "Daily" },
              { id: "weekly", label: "Weekly" },
              { id: "never", label: "Never", disabled: true }
            ]}
            onChange={(value) => {
              delivery.value = value;
            }}
          />
        </div>
      </section>
      <section className="mui-card mui-stack demo-section">
        <h2 className="mui-h6">Progress and disclosure</h2>
        <Slider
          id="mui-slider"
          label={() => "Volume"}
          value={() => volume.value}
          min={0}
          max={100}
          step={0.5}
          onChange={(value: string) => {
            volume.value = value;
          }}
          onCommit={(value: string) => {
            volumeCommit.value = value;
          }}
        />
        <p
          id="mui-slider-value"
          className="mui-body2"
        >{`Volume ${volume.value}, committed ${volumeCommit.value}`}</p>
        <Slider
          id="mui-slider-disabled"
          label={() => "Unavailable volume"}
          value={() => 25}
          disabled={() => true}
          onChange={() => {}}
        />
        <LinearProgress
          id="mui-progress"
          label={() => "Example progress"}
          value={() => progress.value}
        />
        <LinearProgress
          id="mui-buffered-progress"
          label={() => "Buffered example progress"}
          value={() => progress.value}
          buffer={() => Math.min(100, progress.value + 25)}
          className="mui-success"
        />
        <CircularProgress
          id="mui-circular-progress"
          label={() => "Circular example progress"}
          value={() => progress.value}
          track
        />
        <button
          id="mui-loading-toggle"
          className="mui-text"
          onClick={() => {
            loading.value = !loading.value;
          }}
        >
          {loading.value ? "Stop loading" : "Start loading"}
        </button>
        <div when={loading.value} className="mui-stack">
          <LinearProgress id="mui-loading" label={() => "Loading example"} />
          <LinearProgress
            id="mui-query"
            label={() => "Checking example"}
            reverse
            className="mui-secondary"
          />
          <CircularProgress id="mui-spinner" label={() => "Loading circular example"} />
        </div>
        <button
          id="mui-progress-next"
          className="mui-text"
          onClick={() => {
            progress.value =
              progress.value >= 100 ? 0 : Math.min(100, progress.value + 12.5);
          }}
        >
          Advance
        </button>
        <Accordion
          id="mui-details"
          label={() => "More information"}
          expanded={() => expanded.value}
          onChange={(value) => {
            expanded.value = value;
          }}
        >
          <p className="mui-body2">
            Pointer and keyboard activation share the same controlled state.
          </p>
          <button id="mui-details-action" className="mui-outlined">
            Panel action
          </button>
        </Accordion>
        <Accordion
          id="mui-details-disabled"
          label={() => "Unavailable information"}
          expanded={() => false}
          disabled={() => true}
          onChange={() => {}}
        >
          <p>Unavailable</p>
        </Accordion>
      </section>
      <section className="mui-card mui-stack demo-section">
        <h2 className="mui-h6">Dialog</h2>
        <div className="mui-row">
          <button
            id="mui-dialog-open"
            className="mui-filled"
            onClick={() => {
              dialogOpen.value = true;
            }}
          >
            Open dialog
          </button>
          <p id="mui-dialog-result" className="mui-body2">
            {dialogSaved.value ? "Saved" : "Nothing saved yet"}
          </p>
        </div>
        <Dialog
          id="mui-dialog"
          open={() => dialogOpen.value}
          label={() => "Save changes"}
          width={() => 420}
          onCancel={() => {
            dialogOpen.value = false;
          }}
        >
          <p className="mui-body1">Your draft stays on this device.</p>
          <div className="mui-row">
            <input
              id="mui-dialog-notify"
              type="checkbox"
              checked={dialogNotify.value}
              aria-label="Also copy me"
              onInput={(value: boolean) => {
                dialogNotify.value = value;
              }}
            />
            <label for="mui-dialog-notify" className="mui-body2">
              Also copy me
            </label>
          </div>
          <div className="mui-row" style="justify-content: flex-end;">
            <button
              id="mui-dialog-cancel"
              className="mui-text"
              onClick={() => {
                dialogOpen.value = false;
              }}
            >
              Cancel
            </button>
            <button
              id="mui-dialog-save"
              className="mui-filled"
              onClick={() => {
                dialogSaved.value = true;
                dialogOpen.value = false;
              }}
            >
              Save
            </button>
          </div>
        </Dialog>
      </section>
    </main>
  );
}

export default (
  <window title="Material UI" w={960} h={800} bg="#fafafa">
    <Screen />
  </window>
);
