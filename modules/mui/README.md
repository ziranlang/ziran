# mui — Material UI theme

An optional, app-independent theme for browser, Linux and Android ZX apps. It
contains CSS resources and small, separately imported theme helpers, without a
React runtime, service, icon library or Cairo dependency. Headless programs can
use the color and theme helpers without importing styles or a UI host.

```tsx
import "../../modules/mui";

export default <main className="mui">
  <section className="mui-card">
    <h1 className="mui-h6">Profile</h1>
    <label htmlFor="name">Name</label>
    <input id="name"/>
    <button className="mui-filled">Save</button>
  </section>
</main>;
```

All default element styles are scoped under `.mui`. `:where()` keeps their
specificity low so app classes can change layout and appearance. Semantic heading
levels and visual size are independent: use `mui-h6` on an `h1` for a compact
screen title. Import app overrides after this module.

## Theme system

| Area | API |
| --- | --- |
| Color schemes | `mui` defaults to light; `mui mui-light` / `mui mui-dark` select a scheme; scopes can be nested |
| Semantic palettes | `primary`, `secondary`, `error`, `warning`, `info`, `success` |
| Palette tokens | `--mui-{palette}-{main,light,dark,contrast,container,on-container,hover,pressed}` |
| Surface tokens | `--mui-background`, `--mui-surface`, `--mui-surface-container`, `--mui-surface-raised` |
| Text and state tokens | `--mui-text`, `--mui-text-secondary`, `--mui-text-disabled`, `--mui-divider`, `--mui-outline`, `--mui-hover`, `--mui-selected`, `--mui-pressed`, `--mui-disabled`, `--mui-on-disabled` |
| Typography | `mui-h1` … `mui-h6`, `mui-subtitle1`, `mui-subtitle2`, `mui-body1`, `mui-body2`, `mui-button`, `mui-caption`, `mui-overline` |
| Text utilities | `mui-text-primary`, `mui-text-secondary`, `mui-text-disabled`, `mui-align-left`, `mui-align-center`, `mui-align-right` |
| Spacing | `--mui-space-0` … `--mui-space-12`, in 8px increments |
| Shape utilities | `mui-square`, `mui-rounded`, `mui-pill` |
| Shapes | `--mui-radius`, `--mui-radius-card`, `--mui-radius-dialog`, `--mui-radius-pill` |
| Density | Default, `mui-compact`, `mui-comfortable`; affects controls, fields and list items |
| Density tokens | `--mui-control-height`, `--mui-control-padding`, `--mui-field-padding`, `--mui-item-padding` |
| Focus | `--mui-focus-width`, `--mui-focus-offset`; visible keyboard focus uses the semantic tone |
| Elevation | `mui-elevation-0` … `mui-elevation-24`, backed by `--mui-elevation-0` … `--mui-elevation-24` |

The thirteen type variants include their size, numeric weight, line height and
letter spacing. Native text measurement, wrapping, painting and editing use
those metrics. Elevations contain independent umbra, penumbra and ambient shadow
layers. Native painters cache shadow shapes and include the shadows in retained
frame damage; changing a nearby control does not repaint stationary icons.

Choose a scheme with classes, including when the app follows an account setting.
Each nested independent scheme starts a new `.mui` scope:

```tsx
<main className={`mui ${dark.value ? "mui-dark" : "mui-light"}`}>
  <section className="mui mui-dark mui-card">Independent dark surface</section>
</main>
```

Override tokens in CSS or inline style on a scope. Overrides inherit into its
controls; theme defaults never write app data or choose an account.

Native author styles apply normal rules, normal inline styles, important rules,
then important inline styles. `!important` on a custom property controls that
variable's declaration priority; it does not make properties using `var()`
important. An explicitly set child variable overrides its inherited value.
JSX styling shortcuts enter this same cascade, with the explicit `style` string
last, independently of JSX attribute order. CSS layers and other cascade origins
are not implemented by the native engine.

`createTheme` generates the same tokens as plain data. Import it separately from
the styles, so headless code does not acquire a UI dependency:

```tsx
import "../../modules/mui";
import { createTheme, spacing } from "../../modules/mui/theme";

const theme = createTheme({
  mode: "dark",
  palette: {primary: "#006c4c", secondary: "#ffab40"},
  spacing: 6,
  radius: 6,
  density: "compact",
  typography: {h4: {size: 32, weight: 500, lineHeight: 1.25}}
})!;

// Check for undefined first when options come from user data.
export default <main className={theme.className} style={theme.style}>
  <h1 className="mui-h4">Profile</h1>
  <section style={`padding:${spacing(theme, 1, 2)};`}>Content</section>
</main>;
```

The six palette entries accept `#rgb` or `#rrggbb`. Each generates its complete
light/dark, contrast, container, hover and pressed tokens. Contrast text chooses
black or white using sRGB luminance; hover and pressed colors preserve readable
contrast. `colors.ts` exports `normalizeColor`, `mixColor`, `luminance`,
`contrastRatio`, `contrastText` and `createPalette` without importing CSS.
Invalid colors return an empty string or `undefined` for a palette; invalid
luminance/contrast calculations return `NaN`.

`createTheme` returns `undefined` for invalid numeric options or colors. Spacing
accepts 0–128px and radius 0–63px. Typography accepts 1–255px size, weight
100–900 in steps of 10, line height 0–20, and tracking −32–64px. The
`--mui-{variant}-{size,weight,line-height,letter-spacing}` tokens can also be
overridden directly. `spacing(theme, a, b?, c?, d?)` supports fractional and
negative factors and returns CSS shorthand; an invalid factor returns `""`.

```css
.mui.brand {
  --mui-primary-main: #006c4c;
  --mui-primary-contrast: #ffffff;
  --mui-primary-hover: #005239;
  --mui-primary-pressed: #003e2b;
  --mui-primary-container: #d9f2e3;
  --mui-primary-on-container: #113d25;
  --mui-radius: 8px;
}
```

## Component styling

These are styles for semantic elements and the existing UI modules. Behavior,
validation, accessibility names and data belong to the app or component.

| Element | Variants and states |
| --- | --- |
| `button` | Default, `mui-filled`, `mui-outlined`, `mui-text`, `mui-tonal`, `mui-icon-button`; `mui-small` / `mui-large`; hover, pressed, disabled and keyboard focus |
| `input`, `textarea`, `select` | Outlined default, `mui-field-filled`, `mui-field-error`; hover, focused, disabled and keyboard focus |
| Checkbox | Separately imported `Checkbox` from `mui/checkbox`; real input, checked/indeterminate/disabled/focus states and an associated label |
| Radio group | Separately imported `RadioGroup` from `mui/radio-group`; real named inputs, controlled selection, disabled choices, arrow navigation and one Tab stop |
| Switch | Separately imported `Switch` from `mui/switch`; controlled state, disabled and keyboard activation |
| Slider | Separately imported `Slider` from `mui/slider`; actual range input, live changes, final commits, decimal steps, disabled and keyboard states |
| Linear progress | Separately imported `LinearProgress` from `mui/linear-progress`; determinate, buffered, indeterminate and reverse/query motion, custom ranges and semantic tones |
| Circular progress | Separately imported `CircularProgress` from `mui/circular-progress`; determinate and indeterminate motion, custom ranges, size/thickness, optional track and semantic tones |
| Accordion | Separately imported `Accordion` from `mui/accordion`; controlled expansion, disabled state, pointer and keyboard activation |
| Supporting field text | `mui-helper`, `mui-helper-error` |
| Form layout | `mui-form-control`, `mui-form-label`; focused labels via `:focus-within`, `aria-invalid` and read-only field styling |
| Paper and cards | `mui-paper`, `mui-card`, `mui-card-outlined`, any elevation |
| Dialog surface | `mui-dialog` on an existing dialog component |
| Dividers | `mui-divider` |
| Navigation surfaces | `mui-toolbar`, `mui-appbar` |
| Tabs | Separately imported `Tabs` and `TabPanel` from `mui/tabs`; controlled selection, horizontal/vertical navigation, automatic/manual activation, disabled and focus states |
| Menus | Separately imported `Menu` from `mui/menu`; controlled opening and selection, real top layer, anchored placement, dismissal, checked items and keyboard navigation |
| Breadcrumbs | `mui-breadcrumbs` |
| Dialog sections | `mui-dialog-title`, `mui-dialog-content`, `mui-dialog-actions` |
| Card sections | `mui-card-content`, `mui-card-actions` |
| Status surfaces | `mui-snackbar`, `mui-badge`, `mui-accordion` |
| Lists | `mui-list`, `mui-list-item`, `mui-selected` |
| Chips | `mui-chip` |
| Alerts | `mui-alert`, `mui-alert-filled`, `mui-alert-outlined` |
| Images and popups | `mui-avatar`, `mui-tooltip` |
| Table layout | `mui-table-row`, `mui-table-cell`, `mui-table-head` |

Add `mui-primary`, `mui-secondary`, `mui-error`, `mui-warning`, `mui-info` or
`mui-success` to a control, chip or alert to choose its semantic tone. Disabled
controls retain disabled styling even with a filled or semantic variant.

```tsx
<button className="mui-filled mui-error">Delete</button>
<p className="mui-alert mui-success">Saved</p>
```

Checkbox and radio callbacks receive a boolean; text editing callbacks receive
a string. Native controls support click, associated labels, Space activation,
and arrow navigation within a named radio group. Controlled `checked` values
come from app state; `defaultChecked` initializes persistent uncontrolled state.
Disabled choices do not activate.

`Checkbox` includes its visible label and supports controlled `checked` or
uncontrolled `defaultChecked`. Its independent `indeterminate` binding displays
a dash and exposes a mixed accessibility state without changing its boolean
checkedness. Activation requests the opposite checkedness; update the app's
mixed binding when the selection changes. It does not introduce a third form
value. The browser sets the actual DOM property, not an invented HTML attribute.
Native checkbox selectors support `:indeterminate`; the radio-group and native
HTML progress meanings of that selector remain unimplemented.

```tsx
import { Checkbox } from "../../modules/mui/checkbox";

<Checkbox id="all" label={()=>"All tasks"}
  checked={()=>first.value && second.value}
  indeterminate={()=>first.value!==second.value}
  onChange={value=>{first.value=value;second.value=value;}}/>;
```

`RadioGroup` takes items with stable unique `{id,label,disabled?}` values, a
selected-ID binding and an `onChange` callback. Its visible labels activate
real named radio inputs. Arrows skip disabled choices and wrap; only the selected
enabled choice enters the Tab sequence. If there is no enabled selection, the
first enabled choice enters it. `row` changes the layout; `disabled` disables the
whole group. The group ID supplies its form name unless `name` is specified.
`required` marks the group and its controls; native form validation/submission
remain separate, incomplete HTML features.

```tsx
import { RadioGroup } from "../../modules/mui/radio-group";

<RadioGroup id="frequency" label={()=>"Frequency"} row value={()=>frequency.value}
  items={()=>[{id:"daily",label:"Daily"},{id:"weekly",label:"Weekly"}]}
  onChange={value=>{frequency.value=value;}}/>;
```

Both modules accept `className` for semantic tones, disabled bindings and
`required`. Checkbox also accepts `name` and a string form `value`.
Android 36+ exposes partial checked state directly; earlier supported platforms
publish the same checked-state extra read by current AndroidX accessibility
services. Actual announcements depend on the installed service and have not
been verified on the unavailable Moto.

`Slider` uses the shared `input type="range"` implementation. Pointer capture
keeps a drag active outside the track. Arrow keys adjust one step; Home/End select
the bounds, and Page Up/Down adjust a larger interval. Native labels focus the
control without opening the text keyboard. Android exposes a SeekBar with range
information and accessibility increment, decrement and set-progress actions.
Android's numeric RangeInfo is limited to its float range; accessible value text
and increment/decrement remain available for larger finite double values.

```tsx
import { Slider } from "../../modules/mui/slider";

const volume = signal("37.5");
<Slider id="volume" label={()=>"Volume"} value={()=>volume.value}
  min={0} max={100} step={0.5} onChange={value=>{volume.value=value;}}/>;
```

Callbacks receive the input's numeric **string**, like other HTML input values.
`onChange` receives live updates; optional `onCommit` receives the completed
pointer or keyboard change. `valueText` supplies an optional accessible text
binding. `className` selects a semantic tone. Underlying range inputs also support
uncontrolled `defaultValue`, preserving the edited value across host refreshes.
Bounds and step changes sanitize that value; removing and recreating the input
resets its uncontrolled state. Missing bounds default to 0–100, missing steps to
1; `step="any"` allows continuous values. Invalid values use the HTML range
default and values snap to the step lattice with positive-direction ties.
This currently implements a horizontal single-value slider. Vertical and
multi-thumb sliders, marks and floating value labels remain unimplemented.

```tsx
import { signal } from "ziran";
import { Switch } from "../../modules/mui/switch";

const enabled = signal(false);
<Switch id="sync" label={()=>"Automatic sync"}
  checked={()=>enabled.value} onChange={value=>{enabled.value=value;}}/>;
```

`LinearProgress` takes a stable ID and an accessible label. A binding for its
`value` selects determinate progress. It defaults to a 0–100 range; `min` and `max` set another finite increasing
range. Values are clamped to that range. Invalid numbers or ranges render no
indicator. The headless `progressValue` helper in `mui/progress` returns
`undefined` for the same invalid inputs. Fractional values retain their precision
in the shared flex layout and accessible value text.
Finite bounds remain valid even when their difference exceeds the numeric range.

```tsx
import { LinearProgress } from "../../modules/mui/linear-progress";

<LinearProgress id="upload" label={()=>"Upload"} value={()=>uploaded.value}
  min={0} max={totalBytes} className="mui-success"/>;
```

An optional `buffer` binding displays available data behind completed progress.
Both values use the same range and clamp to its bounds. If the clamped buffer is
less than completed progress, or either value is invalid, no indicator renders.
The completed portion uses the semantic tone; the buffered portion uses its
container color; the remaining track uses the disabled surface color. Accessible
range values describe completed progress. Include buffering details in
`valueText` when useful. `bufferedProgressValue` provides the same validation and
normalization as a headless helper.

```tsx
<LinearProgress id="playback" label={()=>"Playback"} max={duration}
  value={()=>played.value} buffer={()=>downloaded.value}
  valueText={()=>`${played.value} seconds played, ${downloaded.value} seconds buffered`}/>;
```

Both progress components accept an optional `valueText` binding for meaningful
accessible values such as “3 of 10 files”. Without it, they expose the numeric
value. Neither steals focus or adds a Tab stop.
Android exposes their numeric range as a passive ProgressBar, without slider
adjustment actions. Numeric RangeInfo uses Android's float range; value text
remains available for larger finite values.

`CircularProgress` uses an SVG arc starting at twelve o'clock and advancing
clockwise. It shares the same range validation and clamping. `size` is an integer
CSS-pixel diameter (default 40, range 1–32767); `thickness` is the stroke width
in its 40×40 viewBox (default 3.6, greater than 0 and less than 40). An invalid
size or thickness renders no indicator. `track` adds a faint complete ring.
Both dimensions also accept bindings, for example `size={()=>diameter.value}`.
`circularProgressPath` is a pure helper in `mui/progress`.

```tsx
import { CircularProgress } from "../../modules/mui/circular-progress";

<CircularProgress id="export" label={()=>"Export"} value={()=>exported.value}
  max={fileCount} size={48} thickness={4} track
  valueText={()=>`${exported.value} of ${fileCount} files`} className="mui-success"/>;
```

Omit `value` for indeterminate progress. Linear progress sweeps a segment across
its track; `reverse` reverses that motion for a query. Circular progress rotates
and smoothly grows/shrinks its arc. Indeterminate indicators expose no numeric
range or fabricated percentage. A buffer requires a determinate value.

```tsx
<LinearProgress id="loading" label={()=>"Loading"}/>;
<LinearProgress id="query" label={()=>"Checking"} reverse/>;
<CircularProgress id="busy" label={()=>"Saving"}/>;
```

Motion uses the shared optional UI host's frame scheduling on all three
platforms. A determinate indicator requests no frames. Removing its parent with
`when` or hiding it with `display:none` stops animation callbacks. The pure
`linearProgressFrame` and `circularProgressFrame` helpers expose its geometry;
`circularProgressPath` also accepts a clockwise rotation in degrees. Buffered
tracks are solid; dotted-buffer animation, CSS transitions and automatic system
reduced-motion preference handling remain unimplemented.

`Accordion` takes bindings for its label and expansion state and an `onChange`
callback. Its header is an `h3` containing a normal button. Enter, Space and
pointer activation request a state change; disabled headers do not activate.
The expanded panel is a labelled region; collapsed content is absent from
layout, focus navigation and the accessibility tree. The app can use a shared
signal to keep only one section open. IDs must be unique across the page.

```tsx
import { Accordion } from "../../modules/mui/accordion";

<Accordion id="details" label={()=>"Details"} expanded={()=>details.value}
  onChange={value=>{details.value=value;}}>
  <p>More information</p>
</Accordion>;
```

`Tabs` takes a binding for its items (`{id,label,disabled?}`), the selected ID and
an `onChange` callback. One enabled tab enters the Tab sequence. Arrow keys wrap
within the list and skip disabled items; Home/End move to its first/last enabled
tab. Vertical lists use Up/Down. Selection follows arrows by default;
`activation="manual"` waits for Enter, Space or pointer activation. `TabPanel`
links its accessible name to its tab and removes inactive content from layout,
focus and accessibility. Use stable, unique IDs without whitespace for both the
list and its items.

```tsx
import { Tabs, TabPanel } from "../../modules/mui/tabs";

<Tabs id="settings" label={()=>"Settings"}
  items={()=>[{id:"profile",label:"Profile"},{id:"account",label:"Account"}]}
  value={()=>section.value} onChange={value=>{section.value=value;}}/>;
<TabPanel tabs="settings" value="profile" selected={()=>section.value}>
  <p>Profile settings</p>
</TabPanel>;
```

`Menu` owns focus navigation and uses the shared `ui/popover` module for its
surface. The app owns the open state, actions and checked/radio values. Its
trigger supports Enter, Space and Up/Down; menu items support wrapping Up/Down,
Home/End and buffered label search. Disabled items remain reachable with arrows
and cannot activate. Separators are skipped. Escape restores the trigger;
Tab/Shift-Tab close the menu and continue through the page. Outside presses close
it and still reach the pressed control. Action, checkbox and radio selections
call `onSelect` and request closing. Supply stable unique item IDs.

```tsx
import { Menu } from "../../modules/mui/menu";

<Menu id="actions" label={()=>"Actions"} open={()=>menuOpen.value}
  onOpenChange={value=>{menuOpen.value=value;}}
  items={()=>[{id:"edit",label:"Edit"},{id:"archive",label:"Archive"}]}
  onSelect={id=>{performAction(id);}}/>;
```

`placement` accepts `bottom-start` (default), `bottom-end`, `top-start` or
`top-end`; `width` defaults to 240px. `className` styles the scope and
`triggerClassName` styles its button. Placement flips vertically and fits the
viewport when needed. Long lists scroll; keyboard focus reveals their items.
Theme scopes, colors and density inherit normally. Menus also work inside a
modal dialog. The browser uses manual HTML popovers; native rendering uses the
same optional UI host. Menu behavior follows the relevant
[APG menu-button and menu patterns](https://www.w3.org/WAI/ARIA/apg/patterns/menu-button/).
Nested submenus, menubars and context-menu invocation remain unimplemented.
Label search folds ASCII case and matches other characters literally; full
Unicode case folding and RTL placement are not implemented.

Snackbar lifetime still belongs to the caller. Its class styles the supplied
state. The native HTML intrinsics
`progress` and `meter` remain unimplemented; their browser
accent styles do not imply native widget support. HTML picker/validation coverage
is tracked separately from this theme.

## Layout

`mui-stack` is a vertical flex stack; `mui-row` is a horizontal aligned row;
`mui-grow` consumes remaining flex space; `mui-full-width` fills its parent.
Their gap uses `--mui-space-2`.
`mui-responsive` switches from a column to a row at 600 CSS pixels.
`mui-container` provides responsive gutters and a 1200px maximum width;
`mui-container-sm`, `mui-container-md`, `mui-container-lg` and `mui-container-xl` set the corresponding
maximum widths above 600, 900, 1200 and 1536px. Small toolbars and dialogs use tighter
gutters below 600px. Native media queries update when the viewport changes.

## Files and verification

`palette.css` owns colors; `foundation.css` owns tokens, density and scoped reset;
`typography.css` owns the type scale; `controls.css` owns control variants and
states; `selection.css` owns checkbox/radio/switch/form styles;
`navigation.css` owns navigation and component sections; `surfaces.css` owns
elevation and component surfaces; `layout.css` owns responsive layout.
`progress.css` and `accordion.css` style the corresponding optional components.
`index.ts` embeds those resources once. `theme.ts`, `colors.ts` and `progress.ts`
are headless helpers; `switch.tsx`, `slider.tsx`, `tabs.tsx`, `menu.tsx`,
`linear-progress.tsx`, `circular-progress.tsx` and `accordion.tsx` are
separately imported components. `checkbox.tsx` and `radio-group.tsx` provide the
corresponding labelled selection controls.

Run the interactive [showcase](../../examples/mui/main.tsx):

```sh
./ziran run examples/mui/main.tsx
./ziran build examples/mui/main.tsx --target native -o build/mui
./ziran build examples/mui/main.tsx --target web -o build/mui-web
```

The opt-in `npm run coverage:css` suite measures the shared native CSS engine,
including typography, shadows, theme variables, states and media queries. It is
not a claim of full CSS coverage. This module implements Ziran's Material theme;
it does not expose the React MUI component API. The organization follows
[MUI's theme system](https://mui.com/material-ui/customization/theming/).
