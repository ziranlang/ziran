#!/bin/sh
# Real registry and a single source build per entry.
set -eu
sdk=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d)
trap 'rm -r "$work"' EXIT
cd "$work"
cat > ziran.toml <<'TOML'
[entries]
hello = "main.ts"
[build]
converters = ["zx2native", "zx2asm"]
TOML
echo 'console.log(61723);' > main.ts
"$sdk/ziran" build . --target zx
"$sdk/ziran"
test "$(build/hello)" = 61723
test -s "$sdk/build/tools/converters/zx2asm.zx"
clang -c build/hello.s -o build/hello.o
sha256sum build/hello.zx > input.sha256
rm main.ts
# A cached converter must work with the origin unreachable and source absent.
export https_proxy=http://127.0.0.1:1 no_proxy= HTTPS_PROXY=http://127.0.0.1:1 NO_PROXY=
"$sdk/zx2native" build/hello.zx -o build/offline
test "$(build/offline)" = 61723
"$sdk/zx2asm" build/hello.zx -o build/offline.s
cmp build/hello.s build/offline.s
# Several modules in the converter define identical private helper names.
"$sdk/zx2asm" "$sdk/build/tools/converters/zx2asm.zx" -o build/converter.s
test "$(grep -c '^# ZX unit module-' build/converter.s)" -gt 1
clang -c build/converter.s -o build/converter.o
if "$sdk/ziran" zx2native build/hello.zx -o build/hello.zx; then exit 1; fi
sha256sum -c input.sha256
# A damaged converter is fetched again, which fails here.
mkdir -p other/tools/converters
{ cat "$sdk/build/tools/converters/zx2native.zx"; printf x; } > other/tools/converters/zx2native.zx
if BUILD_DIR=$PWD/other PYTHONPATH=$sdk/tools/converters python3 -c \
    'from registry import tool_image; tool_image("zx2native")' 2> error; then exit 1; fi
grep -q 'Fetching zx2native' error
if "$sdk/ziran" zx2exe build/hello.zx -o build/unavailable.exe; then exit 1; fi
test ! -e build/unavailable.exe
for invalid in '["zx2unknown"]' '["zx2native", "zx2native"]' '"zx2native"'; do
    printf '[build]\nconverters = %s\n' "$invalid" > ziran.toml
    if "$sdk/ziran" build . 2> error; then exit 1; fi
    grep -q converter error
done
cat > ziran.toml <<'TOML'
[entries]
app = "main.ts"
app-web = "other.ts"
[build]
converters = ["zx2wasm"]
TOML
if "$sdk/ziran" build . 2> error; then exit 1; fi
grep -q 'conflicting project outputs at build/app-web.zx' error
echo 'PASS project selection, pinned download, offline cache and rejection checks'
