# Kryon applications on Ziran: Explorer, Terminal and Workbook

Owner, 2026-12-09: make an `apps/kryon` folder for applications built with
Ziran that are not modules but actual apps, porting Explorer, Workbook and
Terminal there, each in its own repository.

## Remaining work

- Workbook: hierarchy row marked porting; its lane moves the checkout itself.
- Modules reads live manifests, documentation, CI status and numbered package
  index generations through `ziran/http`. A private Chromium run verified
  registry generation 11, module navigation, theme, search and independent pane
  scrolling. Production activation still requires Gitea CORS for
  `https://ziran-lang.org` and deployment of the verified web build at
  `/modules/`.

## Verification

- `make check` and `npm run format:check` stay green in the Ziran root.
- Each application builds a native binary with `ziran build --target native`
  and runs on a private Xvfb display.
- Each milestone is committed and pushed as Waozi; pushes report "pushed, CI
  not checked yet".
