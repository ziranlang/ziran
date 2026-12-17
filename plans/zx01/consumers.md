# ZX consumer inventory

## Current ZX01 consumers

The SDK writes [ZX01 revision 1](../zx/image.md) by default. Rebuild earlier
images from source. The [LLVM backend](llvm.md) consumes the reopened
verified graph. [Current measurements](migration.md) track execution separately from decoding.

The [current reader inventory](consumer-images-current.json) covers all four
tracked SDK images at `74d293336` (Explorer, Kanban, Terminal and Workbook).
The native inspector and web reader agreed on the compared graph metadata
and each rejected all 16 damaged or incompatible inputs. This establishes
decoding compatibility only. Launch, installed behavior and source rebuilds
need separate evidence.

On the Moto e6 play (ARMv7, API 28), Inner Breeze loaded the signed catalog's
Pacer image `41f9567c39c2` offline after download. The [matched Android series](adaptive-guest.md#presentation-with-identical-images)
used the same host `c9c7d827ac29` in both modes. Each mode completed 30 cold
and 30 warm opens with an acknowledged round and close. All first inputs
ran portably. During [sustained use](adaptive-guest.md#sustained-interaction-with-identical-images),
101 of 258 entries ran natively in adaptive mode. Both modes persisted 41
rounds through the broker, including the action after resume.

Keep adaptive execution opt-in. First-input p95 rose by 6.68% cold and
10.72% warm. Peak sampled PSS rose by 20.78%. Physical ARM64 measurements,
production delivery and channel approval remain open. See the [integration
checks](portable-guest.md#inner-breeze-integration-gates-2026-12-16-review)
for the scope of the development runs.
