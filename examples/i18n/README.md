# Translation example

This small development window demonstrates the `ziran/i18n` package lookup
with English, German and Spanish catalogs. Its button changes the language.
It was previously the scratch app `apps/probe`; it is not a released product.

Run `ziran install` in `examples/i18n/` after cloning; `ziran update` there
refreshes its lock. Then, from the repository root:

```sh
./ziran check examples/i18n/main.tsx
./ziran run examples/i18n/main.tsx
./ziran build examples/i18n/main.tsx --target native -o build/i18n-example
```
