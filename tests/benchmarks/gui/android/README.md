# Diary editing on Android

[Measured samples](diary-moto.json) cover three local ARMv7 builds of the same
Diary image on a Moto e6 play running Android 9. Each APK had a separate test
identity from the regular app. All three use the same test identity, Gboard,
compiled application bodies and test input. The baseline already includes the
selection and oversized texture fixes. The second build reuses row measurements
and instruments native startup. The third adds direct accessibility focus.

| Median time to correct visible caret | Baseline | Row reuse | Row reuse and focus |
| --- | ---: | ---: | ---: |
| Empty entry, Enter | 53.5 ms | 55.5 ms | 55 ms |
| Empty entry, Backspace | 38 ms | 39 ms | 42 ms |
| 80 lines, Enter | 453 ms | 86 ms | 86.5 ms |
| 80 lines, Backspace | 297 ms | 54 ms | 54.5 ms |

Start in a blank, isolated profile. For one cycle, tap Enter 12 times and
Backspace 12 times on Gboard. Run two cycles. Paste the 64 numbered parts in
`input` as one paragraph, preserving the trailing space on every part. Check
that 3,766 characters wrap to 80 visual lines. Repeat both cycles. The arrays
retain all 24 observations per key and input in order.

Measure from the release of each key. Poll the UI thread every 8 ms until the
expected field is focused, its content and collapsed selection match, and its
revision advances. Record this as `editorMs`. For `visibleMs`, also require the
caret point to lie within the editor clip and above the keyboard. Fail the run
on a mismatch after 1.8 seconds. This samples geometry, so the times include
polling delay and do not measure physical display latency.

For `processColdMs`, record Android's `am start -S -W` TotalTime on six
launches with the installed app and warm filesystem caches. Exclude the first
launch when comparing medians. The medians were 969, 991 and 980 ms. These runs
show no startup speedup. In the third build the median time spent validating
and decoding the image was 250 ms. Native binding took 0.51 ms. See the
[phase definitions](../../../android/packaged-image.md) for timing boundaries.

The wall-clock figures describe this device and this session. Run
`make -j1 -f tests/ui/text_selection.mk check-text-selection` for the portable
regression check. It compares cached and fresh layout and counts measurement
calls without a device-specific time threshold.
