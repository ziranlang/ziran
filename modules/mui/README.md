# mui — Material UI theme

An optional, app-independent theme for browser, Linux and Android ZX apps. It
contains CSS resources, without a React runtime, service, icon library or Cairo
dependency. Headless programs import none of it.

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
| Supporting field text | `mui-helper`, `mui-helper-error` |
| Paper and cards | `mui-paper`, `mui-card`, `mui-card-outlined`, any elevation |
| Dialog surface | `mui-dialog` on an existing dialog component |
| Dividers | `mui-divider` |
| Navigation surfaces | `mui-toolbar`, `mui-appbar` |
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

## Layout

`mui-stack` is a vertical flex stack; `mui-row` is a horizontal aligned row;
`mui-grow` consumes remaining flex space. Their gap uses `--mui-space-2`.
`mui-responsive` switches from a column to a row at 600 CSS pixels.
`mui-container` provides responsive gutters and a 1200px maximum width;
`mui-container-sm`, `mui-container-md`, `mui-container-lg` and `mui-container-xl` set the corresponding
maximum widths above 600, 900, 1200 and 1536px. Small toolbars and dialogs use tighter
gutters below 600px. Native media queries update when the viewport changes.

## Files and verification

`palette.css` owns colors; `foundation.css` owns tokens, density and scoped reset;
`typography.css` owns the type scale; `controls.css` owns control variants and
states; `surfaces.css` owns elevation and component surfaces; `layout.css` owns
responsive layout. `index.ts` embeds those resources once.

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
