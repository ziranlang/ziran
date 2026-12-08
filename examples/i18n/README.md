# Translation example

This small development window demonstrates the generic `modules/i18n` lookup
with English, German and Spanish catalogs. Its button changes the language.
It was previously the scratch app `apps/probe`; it is not a released product.

Run from the Tao root:

```sh
./ziran check examples/i18n/main.tsx
./ziran run examples/i18n/main.tsx
./ziran build examples/i18n/main.tsx --target native -o build/i18n-example
```
