# Account forms cookbook

Run from the Ziran checkout:

```sh
./ziran run examples/account-forms/main.tsx
./ziran build examples/account-forms/main.tsx --target native -o build/account-forms
./ziran build examples/account-forms/main.tsx --target web -o build/account-forms-web
./android/build.sh build examples/account-forms/main.tsx
```

The five navigation links show Account, Sign in, selected-key Import, Export and
optional device PIN. Theme and disabled controls expose both appearances and
field/button states. This is a UI example with a sample identity and selected-file
preview. It performs no authentication, key parsing, file export or PIN storage.
`submit` is the application callback to replace with those operations.

`main.tsx` uses the same component tree and CSS on native Linux, browser and
Android. There are no browser-only layouts. Its relative module imports exercise
the current checkout. Published apps import `TextField` from
`ziran/mui/text-field` and the shared styles from `ziran/mui`.

Use a semantic `<form onSubmit={save} noValidate>` and a `type="submit"` button.
Keep validation in the handler and bind errors to the field; `noValidate` avoids
browser constraint validation differing from application validation. Non-submit
controls inside forms, including password reveal, use `type="button"`. An
`onClick` or `onKeyDown` returning true consumes the event and its default action.
Textareas retain Enter for newlines. Enter in a single-line field activates the
first submitter; a disabled default submitter suppresses submission. Without a
submitter, only a form with one single-line field submits implicitly.

`TextField` is implemented in C. Its TS interface only supplies typed bindings:

```tsx
<TextField
  id="password"
  label={() => "Password"}
  type="password"
  value={() => password.value}
  onInput={(value) => { password.value = value; }}
  error={() => error.value}
  autoComplete="current-password"
  reveal
  showLabel={() => "Show"}
  hideLabel={() => "Hide"}
/>
```

The label targets the input ID. Helper/error text, disabled and read-only values
are reactive. Password reveal maintains its own C state and never submits the
form. Supply translated labels when localizing. `inputMode="numeric"` requests a
numeric keyboard; validate digits in application code.

`.mui-split-card`, `.mui-split-art` and `.mui-split-body` form a responsive card
whose artwork is hidden at 680px or narrower. `.mui-form` and `.mui-form-actions` provide
field/action spacing. `.mui-setting-row` styles a semantic link or button;
`.mui-setting-content` contains its label and `.mui-setting-detail`, followed by
an optional `.mui-setting-chevron`. `.mui-avatar` crops with `object-fit: cover`.
The example CSS supplies product typography, colors, artwork and spacing through
ordinary scoped CSS and MUI tokens, rather than introducing another UI system.

The flower is the approved Entity proposal bitmap, reused from the review assets.

Host fonts have slightly different metrics, so card heights and line positions are
not pixel-identical. Native `overflow: hidden` clips descendants to a rectangle;
the wide artwork can leave a small square corner inside the rounded outer card.
These are renderer limits shared by applications, not alternate example layouts.
