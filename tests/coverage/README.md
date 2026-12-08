# Standards coverage

These suites measure progress toward current HTML, CSS and TypeScript support.
Run them explicitly; `npm run check`, the default build and CI do not invoke them.

```sh
npm run coverage:html
npm run coverage:css
npm run coverage:typescript
npm run coverage -- --output ~/.local/share/ziran/coverage/current.json
```

The runner needs Node 22.18+, Python 3 for reference refreshes, Make and a C11
compiler. `npm ci` installs the pinned reference TypeScript checker. Tests run
sequentially and delete their temporary sources and executables. Reports default
to stdout; `--json` produces the full matrix. `--output` writes a report outside
the checkout. `--require-complete` exits unsuccessfully while any inventory
feature is failing or untested. Normal measurement succeeds when the runner
works, even when it reports unsupported features.

## Current definitions

- HTML: the [WHATWG Living Standard](https://html.spec.whatwg.org/multipage/).
  The conforming index supplies elements, attributes and event handlers; the
  contents index keeps parsing, forms, navigation, storage, workers and other
  specification sections in the matrix. Obsolete authoring elements are excluded
  by WHATWG's conforming index. The obsolete-features chapter is not a target.
- CSS: [W3C Webref](https://github.com/w3c/webref/tree/main/packages/css), currently
  **8.8.2**. Its current consolidated format includes properties, selectors,
  functions, at-rules, descriptors and value types. It uses the latest definition
  in each specification series, including drafts. Prefixed compatibility
  features, explicit legacy aliases and superseded `clip` / `page-break-*`
  properties are recorded with reasons under `excluded`, outside the target.
- TypeScript: the **7.0.2** AST schema and current **ESNext** library declarations,
  including their transitive base declarations. Base declarations remain part of
  modern JavaScript; their historical filenames do not select an old target.
  JSDoc/trivia and synthetic compiler markers are outside the source syntax
  inventory; declarations marked deprecated are recorded separately.
  Fixtures use strict checking, ESNext, ESM and bundler resolution. No older
  target, CommonJS or deprecated compiler options are used by the oracle.

Each `inventory.json` pins the version, primary source and SHA-256. HTML digests
cover the fetched documents; CSS covers the registry archive, whose published
integrity is also verified. The TypeScript digest covers the current AST enum
followed by sorted current library filenames and contents. Inventories follow
JSON Schema **2020-12** in
`inventory.schema.json`. They are checked-in reference data, not generated
application code. Running tests never fetches a newer baseline silently.

Refresh explicitly with `npm run coverage:refresh`. To change the reference
TypeScript release, first update the exact `typescript-reference` development
dependency and lockfile, then refresh. Ziran's production frontend is written in
C; the independent 7.0.2 checker is the test oracle. Unsupported
current constructs remain failures. No older checker substitutes for it.

## Reading results

Every inventory row is `pass`, `fail` or `untested`. A row passes only its
registered cases; this does **not** certify all behavior of that feature.
The report separates case pass rate, inventory features exercised and remaining
untested features. These denominators are explicit and change with baseline
refreshes. A section index or an AST-node list is not an exhaustive list of every
normative assertion. **Full standards conformance is not established**, even if
all currently registered cases pass.

HTML currently tests the native input editor's UTF-16 maxlength handling,
selection replacement and native range value sanitization (bounds, defaults,
steps, ties, decimal endpoints and finite extremes). These range cases test the
numeric implementation; they do not count pointer, keyboard or Android
accessibility behavior as standards coverage. Document parsing, DOM APIs, constraint validation,
submission, multimedia and most other HTML behaviors still need cases and
implementation. These editor tests do not claim end-to-end DOM coverage.

CSS tests Ziran's actual native declaration and selector engine in `src/ui/css`.
Assertions check computed style fields, not browser CSS, including interaction
pseudo-classes and inherited, scoped custom properties. Layout, rendering and
the complete value grammar still need dedicated coverage cases.
Author priority cases cover important rules versus specificity and source order,
inline declarations, shorthand/longhand interactions, custom-variable inheritance
and quoted/commented declaration boundaries. These cases do not cover other
cascade origins or layers. A stylesheet fixture may supply a sixth tuple entry
for the target element's inline style.
Font-host behavior is untested: reaching it in this isolated probe fails
explicitly. The separate property-recognition percentage counts implementation
branches only; partially supported properties count as recognized.

TypeScript cases first compile and run with the pinned reference checker and
Node. Their expected output is checked before testing Ziran. Each supported
fixture then runs through the C ZX interpreter, generated native executable
and portable JS ZX interpreter. A case passes only when all three agree with
the reference. Separate negative cases require both type checkers to reject an
invalid program with the same diagnostic code. A host browser's HTML/CSS engine
supplies no native-coverage credit.
An invalid oracle fixture or unavailable tool is a runner error, not a pass.

Add independent behavior cases in the relevant `cases.ts`, referencing existing
inventory IDs and normative definitions. Keep missing behavior visible; do not
shrink the inventory to inflate percentages. Use current upstream WPT/Test262
cases as the reference when extending behavioral coverage, and retain their
licenses if importing their source.

Current frontend cases also exercise logical-operator result types, indexed
property/array/tuple types, sequential object predicates, short-circuit guard
alternatives and narrowed const values captured by declared functions. Negative
cases keep unsafe assignments, missing indexed properties, widened array element
types and missing interface index signatures visible. These cases do not certify
all TypeScript flow analysis, indexed access or inference rules.
