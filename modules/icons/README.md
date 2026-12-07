# Icons

All 62 general UI icons shipped with Kryon, with the original stable
IDs, names and source rectangles. `assets/` contains the original lossless
WebP sheet and JSON manifest. Mingcute's license is in
`licenses/`; original attribution and upstream paths remain in the manifests.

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
Profile pictures belong to the separate [Entity app](../../apps/entity/README.md). UI icon
IDs retain their original numbers; the removed categories leave intentional gaps.
