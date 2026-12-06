# Translation catalogs

Keep locale text in the application, for example `apps/my-app/i18n/en.txt`:

```text
welcome|Welcome
save|Save
```

Import the files in the application's locale adapter and create its lookup:

```ts
import { createI18n } from "../../modules/i18n/i18n";
import en from "./i18n/en.txt";
import de from "./i18n/de.txt";

export const t = createI18n([en, de]);
// t(0, "welcome") → "Welcome"
```

The app controls locale names, codes and order. The module contains only lookup
logic; no languages, app keys or text. Text imports are embedded in the ZX image,
native executable or web build, so deployment needs no loose catalog files.
The checked compiler uses ordinary imports for wiring instead of the scene
compiler's `@catalog` injection. No translation-specific compiler case is needed.

Rows use the first `|` as the separator. Values may contain further pipes, leading
or trailing spaces, or be empty. LF and CRLF files work. Missing keys and invalid
locale indices return the requested key. Catalogs never select another language.
