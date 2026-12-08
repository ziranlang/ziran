# Icons

This is the generic UI icon module. It contains 62 interface symbols, their
stable IDs and crop metadata, and one lossless WebP atlas. It has no dependency
on the legacy Kryon runtime or build tools.

The artwork in the atlas is derived from MingCute, not newly authored Waozi
artwork. `assets/ui.json` records each source SVG path and pins upstream revision
`ca98bb55513a22ff0dab713aaf7870b512944653`. Four navigation symbols and the
expand symbol have generated source paths in that manifest. The original
catalog IDs remain stable so existing saved app data keeps the same meanings.

[`licenses/mingcute.txt`](licenses/mingcute.txt) contains the Apache 2.0 license
for that upstream artwork. It is attribution for the assets, not an extra icon
library or runtime dependency. The atlas and manifest are embedded resources;
no MingCute package is loaded by an application at runtime.

Import `Icon` from `icon.tsx` for UI or `icons`, `icon(id)`, `iconNamed(name)`
from `catalog.ts` for metadata. Lookups return `undefined` for unknown entries.
ID zero means no icon; all other IDs must exist. `Icon` accepts an `id` reader,
an optional pixel `size`, and an optional accessible `label` reader.
An optional `color` reader tints the alpha mask; omit it to keep original colors.

```tsx
import {Icon} from "../../modules/icons/icon";
<Icon id={() => 6} size={24} label={() => "Done"}/>
```

The compiler embeds imported PNG/WebP bytes in ZX resources. Standalone ZX
modules retain resources when linked; native output embeds them too. No
JavaScript image files, external asset server or runtime source tree is needed.
Desktop, Android and browser hosts decode each sheet once and draw its crop.
The module does not depend on Habits.

Logos, programming languages, payments, platforms and tiles are excluded.
Profile pictures belong to the separate [Entity app](../../apps/waozi/entity/README.md). UI icon
IDs retain their original numbers; the removed categories leave intentional gaps.
