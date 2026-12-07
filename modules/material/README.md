# Material theme

Import the stylesheet once from the application's entry point:

```tsx
import "../../modules/material/theme.css";

export function App() {
  return <main className="material">
    <section className="material-card">
      <button className="material-filled">Save</button>
    </section>
  </main>;
}
```

This optional CSS module supplies a shared palette, typography, control shapes,
cards, and hover, pressed, disabled and keyboard focus styles. It has no
TypeScript runtime, React dependency or native graphics dependency. Importing it
embeds the stylesheet in the same ZX application for browser, Linux and Android.
Programs that do not import it carry none of its styles.

Override `--md-*` custom properties in an app stylesheet imported after the
theme. Overrides can be scoped to a parent class and inherit into its controls:

```css
.workspace {
  --md-primary: #6750a4;
  --md-primary-hover: #503b84;
  --md-primary-pressed: #3f2a6e;
}
```

The base button and form-control rules apply throughout an importing document.
Their low specificity lets application classes set dimensions and layout. Use
`material` on each screen root, including standalone screens, to enable its
interaction-state rules. `material-filled` selects the primary action style;
`material-card` adds a padded surface.

The separation of theme tokens and components follows the approach illustrated
by [MUI Core](https://mui.com/core/). This module is a starting Material theme;
it does not implement MUI's component library or certify Material Design
conformance. Shadows, animation, grid layout and the complete CSS value grammar
remain outside the native engine's supported subset. The shared engine lives
in `src/ui/css`; `npm run coverage:css` measures its current behavior separately
from the browser's CSS implementation.
