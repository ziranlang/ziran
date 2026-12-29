#!/usr/bin/env bash
# Focused Test262 behavior sample. Use the suite's pinned reference, frozen
# builds and report checks. Pass --output outside the checkout as usual.
set -euo pipefail
cd "$(dirname "$0")/../../.."
cases=(
  {startsWith,endsWith,includes}/coerced-values-of-position
  startsWith/out-of-bounds-position
  {startsWith,endsWith,includes}/return-abrupt-from-{position{,-as-symbol},searchstring{,-as-symbol,-regexp-test}}
  {startsWith,endsWith,includes,codePointAt,repeat}/{return-abrupt-from-this{,-as-symbol},this-is-{null,undefined}-throws}
  {indexOf,lastIndexOf,charAt,charCodeAt,slice,substring}/this-value-not-obj-coercible
  lastIndexOf/not-a-substring
  {slice,substring}/this-value-tostring-throws-{symbol,toprimitive}
  {charAt,charCodeAt}/pos-coerce-err
  charAt/S9.4_A{1,2}
  at/return-abrupt-from-this
  codePointAt/return-abrupt-from-{object,symbol}-pos-to-integer
  repeat/{count-is-infinity-throws,count-less-than-zero-throws,return-abrupt-from-count{,-as-symbol}}
  {padStart,padEnd}/exception-{fill-string-symbol,not-object-coercible,symbol}
)
printf -v ids 'test/built-ins/String/prototype/%s.js,' "${cases[@]}"
ZIRAN_COVERAGE_JOBS=1 exec node tests/coverage/run.ts javascript --only "${ids%,}" "$@"
