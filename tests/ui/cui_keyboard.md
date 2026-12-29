# CUI semantic keyboard activation

The driver loads the coverage console compiled from the current sources into
the production ZX interpreter and Linux UI host. It registers the real CUI
provider and prepares the ordinary image/render providers. No platform input
implementation is replaced.

```sh
./ziran build tests/coverage/cui/console.tsx --target zx -o build/cui-console.zx
make -j1 -f tests/ui/cui_keyboard.mk build/cui-keyboard-native
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  -u LC_ALL LC_NUMERIC=es_ES.UTF-8 HARMONY_DESKTOP_RECOVERY=0 tools/private-display \
  build/cui-keyboard-native build/cui-console.zx
```

The checks focus Record through the host's semantic focus state, press Enter
and Space, activate Theme to move CUI focus, then refocus Record and press Enter.
Set `LC_NUMERIC` to an installed locale with a decimal comma: the test also checks
that Record’s box has a position and size there and that a host edit to 37.75 retains its fractional part. Each key adds exactly one sample, and another frame adds none. The matching
browser regression lives in `tests/coverage/cui/run.ts`; run it with
`node --experimental-transform-types tests/coverage/run.ts cui --require-complete`.
