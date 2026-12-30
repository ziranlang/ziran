# Behavior checks

These local measurements complement the [inventory](../README.md) and the
[conformance samples](../conformance/README.md). The site reports each profile
separately. Case IDs can overlap and should never be added across profiles.

Run from the Ziran root with the normal compiler dependencies and `npm ci`.
Use Python 3.11 or later, Chromium, Xvfb and the pinned Node and TypeScript
references. The screen reader run also needs Debian Orca, AT-SPI, xfwm4 and a
private D-Bus session. Each runner writes its report outside the checkout.

```sh
python3 -B tests/coverage/behavior/compiler.py --output /tmp/ziran-compiler.json
python3 -B tests/coverage/behavior/language.py --limit 128 --iterations 512 --output /tmp/ziran-language.json
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 tools/private-display node tests/coverage/behavior/web.mjs /tmp/ziran-web.json
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS -u AT_SPI_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 tools/private-display dbus-run-session -- node tests/coverage/behavior/reader.mjs /tmp/ziran-reader.json
```

For the physical Android run, export `ANDROID_SERIAL` with the ADB endpoint,
`ANDROID_PHYSICAL_SERIAL` with the expected physical ID and `ANDROID_NDK_HOME`
with the NDK directory. The runner checks device identity. Host Clang and NDK
Clang compile the same LLVM IR for Linux and Android. The interpreter and web
runtime run the original ZX image. The check compares console output and
removes the temporary Android executable. It installs no APK.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 tools/private-display node tests/coverage/behavior/parity.mjs /tmp/ziran-checkout.json
```

## What counts

- The TypeScript corpus uses the pinned standalone profile at seed 262. The
  default is all eligible files. One score compares acceptance or the first
  reported diagnostic code. A second compares every ordered code and source
  position on the union of rejected inputs. A checker exit by signal or timeout
  is a failed comparison. Compiler messages are excluded. Import cases compare
  valid and invalid consumers against the original library and emitted ZX types.
- `language.py` samples three additional Test262 profiles at seed 941. It
  excludes external includes, oversized files and unsupported harness forms.
  Script negatives use `vm.Script` and module negatives use `node --check`.
  Syntax rejection requires a source diagnostic in the specified code families.
  Exception and async profiles compare nonzero successful assertion counts in
  strict Script wrappers, preserving Script grammar rather than imposing
  Module-only syntax restrictions. Relative imports use the original pinned Test262 fixtures
  beside each test. Cross-realm checks use Node VM contexts and Ziran's
  `createRealm` implementation. A failed reference gets no passing credit;
  its error remains visible in the result. Separate module
  cases and generated programs compare ordered output with the pinned Node.
- Web checks run identical bodies in fresh Chromium documents and Ziran's
  native HTML runtime. A private HTTP and WebSocket origin serves both.
  Handler checks require call, replacement and removal. A handler with no
  positive browser control stays unresolved. Synthetic dispatch excludes
  hardware input. The reader check measures Orca's actual speech trace with
  audio disabled. It requires an independent button announcement before the
  compiled editor journey begins.
- [Rendering](../rendering/README.md) measures pixels, layout and CSSOM values
  separately. Chromium rejection and indistinguishable reference states stay
  unresolved in the computed property profile.

## Publish measurements

```sh
python3 -B website/scripts/site_behavior.py /tmp/ziran-compiler.json /tmp/ziran-language.json \
  /tmp/ziran-web.json /tmp/ziran-reader.json /tmp/ziran-checkout.json \
  /tmp/ziran-rendering.json /tmp/ziran-properties.json
```

The command merges supplied profiles into `website/site/assets/behavior.json` and
regenerates the pages. It validates identity, input hashes, uniqueness, dates
and per-target results. A failed target fails its case. Otherwise any
unresolved target leaves the case unresolved. Inspect the measured scope and
hashes before publishing. New profiles have no historical baseline. Rerunning
an unchanged report preserves the previous comparison. The inventory updater
also compares the previous saved cases. `python3 website/scripts/site_reports.py
render --seed-history` seeds missing inventory comparisons from the previous
published measurements. Then follow the [site checks](../../../website/site/README.md#checks).
