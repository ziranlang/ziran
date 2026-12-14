# JavaScript Test262 coverage beyond the strict SameValue profile

Owner, 2026-12-13: "improve, let's reach 100%" for the JavaScript suite on the
coverage page.

The published inventory is the 6,633 Test262 files the strict SameValue adapter
accepts. The pinned archive has 54,293 JavaScript files; 47,660 are excluded by
the adapter (`tests/coverage/conformance/corpus.py`). Of the 47,888 files under
`built-ins` and `language`, 21,512 need only the genuine `sta.js` and
`assert.js` harness, 8,598 more need harness includes, and the rest need script
scope, negative tests, `async`, `module` or `noStrict` handling.

Rule for this work: widen the published inventory only when the wider profile
passes on ZX, native and portable web, so the public number does not regress.

## Open

- [ ] **Genuine assert harness profile.** 14,918 more files become eligible
  when the Ziran wrapper compiles the genuine `sta.js` and `assert.js` and both
  sides count every completed `assert` call. The latest full local ZX and
  portable snapshot passes 14,584 / 14,918 files (97.8%): 145 throw on ZX,
  47 fail compilation and 142 have no reference result. No additional cases
  fail only on portable web. Compared with the frozen 14,380-pass snapshot,
  this recovers 204 files with no regressions. Of these gains, 28 come from
  removing the extra wrapper block. A separate controlled run restores 40
  missing import fixtures and passes all 40 on ZX and portable with the same
  frozen binaries; these are harness corrections. The full native sweep is
  still needed before widening the published inventory.
  All 1,596 reference-resolved Temporal files pass on ZX, native and portable;
  seven more have no reference result. Eight typed and JavaScript constructor
  probes agree on ZX, native and portable runners. A separate catch-pattern
  fix passes all 125 try-statement cases locally on ZX, native and portable, recovering
  13 failures from the full baseline. Sort and collection fixes pass all 345
  selected cases on ZX and portable and 94 focused native cases. All 528 string
  cases pass on ZX, native and portable, with additional coercion, collation
  and function metadata probes. Buffer
  fixes pass 342 reference-backed cases on all three runners, recovering 70
  failures and retaining all 272 previous passes; three immutable getter cases
  lack a reference result. Array mutations and argument-property creation recover
  21 more failures. Constructor validation and array-like arguments now pass
  all 23 focused Reflect and Array cases on ZX, emitted native and portable web.
  Together with `Function.prototype.apply`, these changes recover six failures.
  The three runners pass all 109 Promise cases with Node 26 results, recovering
  17 failures, and retain all 51 published Promise cases. Ten additional cases
  lack a Node 26 reference result. A separate 33-line comparison covers callback
  metadata, property deletion and `AggregateError` identity on all three.
  ZX, emitted native and portable web pass all 80 URI and `AsyncFunction`
  cases, including four portable function lengths, `AsyncFunction` subclassing
  and four URI calls with `new`. All three match Node 26 on 44 lines of
  function metadata and behavior.
  Array length and copying operations pass 63 selected genuine files on ZX,
  emitted native and portable web; one additional file has no Node reference.
  All three agree with Node 26 on 87 length-coercion assertions and 131 copying
  assertions, including inherited indices, getter order and result length
  validation. `Object.fromEntries` passes all 13 selected genuine files on
  all three runners, recovering six failures. Another 208 assertions agree
  with Node 26 on entry access, key conversion, descriptors and iterator cleanup.
  Numeric conversion order and BigInt errors recover 20 genuine files on all
  three runners. All 443 selected numeric and BigInt files pass on ZX and
  portable web without regressions; another 176 Node assertions pass on all
  three, including rejected radices, negative exponents and oversized shifts.
  Math function names and lengths match Node 26 in 481 assertions on all
  three runners. All 22 reference-backed Math files pass on ZX, emitted native
  and portable web, recovering the two `min` and `max` length failures.
  `Object.hasOwn` receiver validation passes all five selected genuine files
  and 27 additional Node assertions on all three runners.
  Property-key enumeration, descriptors and JSON parsing pass 100 focused
  genuine files and 249 additional Node assertions on all three runners.
  This recovers two inherited-index definition failures and corrects the
  error type for null `Object.getOwnPropertySymbols` arguments.
  Weak-reference constructor validation recovers three genuine files on all
  three runners. Another 132 Node assertions pass on all three, including
  prototype getter ordering, subclasses and unregistered symbols. All 136
  selected weak-reference and weak-collection files pass on ZX and portable.
  Typed-array receiver handling and extracted byte decoders recover six
  genuine files on all three runners. All 19 reference-backed related cases
  pass on all three; one further case has no Node reference. Another 243 Node
  assertions agree on coercion order, numeric indices, inherited writes,
  proxies, decoder identity and subclasses.
  Unary numeric coercion and synchronous generator reentry recover five
  genuine files on all three runners. All 64 related genuine files and 261
  additional Node assertions pass on ZX, emitted native and portable web.
  Object static overrides, prototype argument validation and Error cause
  handling recover five genuine files on all three runners. All 35 related
  files and 284 additional Node assertions pass on all three runners.
  Private brand receiver validation and String prototype metadata recover
  two genuine files. All 10 related files and 57 additional Node assertions
  pass on all three runners. Array flattening recovers another genuine file;
  all eight related files and 41 Node assertions pass on all three runners,
  including custom species objects, inherited indices and Proxy reads.
  Async line-terminator parsing recovers three genuine files. All six related
  files and 13 additional Node assertions pass on all three runners.
  Restricted function property accessors recover four genuine files. All
  234 related files and 54 Node assertions pass on all three runners.
  Lazy for-in enumeration recovers one more file; all 17 related files and
  12 additional Node assertions pass on all three runners.
  Object prototype methods and accessors pass 95 selected cases on
  all three runners, recovering 20 ZX failures and two portable failures.
  Collection and typed-array integrity operations pass all 98 selected cases
  on ZX, emitted native and portable web, recovering 17 failures. A separate
  115-assertion property and integrity probe agrees with Node 26 on all three.
  The complete 119 reference-backed Promise and async behavior cases now
  pass on all three runners, including both `finally` subclass constructor
  counts. Another 43 assertions check adoption, species validation, callback
  identity, microtask order and a chain of 512 adopted promises on all three.
  All 60 disposable stack cases pass on ZX, emitted native and portable web,
  recovering 22 failures. All 23 `using` statement cases pass, including the
  three closures that read a binding before initialization.
  All 2,319 class cases with Node 26 results pass on ZX and portable web.
  All 111 earlier class failures now run successfully on ZX, emitted native
  and portable web. Of the final 26, ten match Node 26 on private access,
  repeated initialization and derived constructors. The 16 decorator and
  auto-accessor syntax cases have no Node 26 reference. They run without
  throwing on all three runners, which also agree on a separate probe of
  decorator order, replacements, accessor storage and private access.
  All nine class cases in the exception and async behavior sample match
  Node 26 on ZX, emitted native and portable web. A separate comparison
  covers private receivers, assignment order and `super` in default parameters.
  Direct class invocation and async disposal returning a Promise also pass
  on all three runners.
  All nine generator object-literal regressions pass on ZX, emitted native
  and portable web. All 58 selected spread cases pass on ZX and portable.
  All 17 async generator cases in the behavior sample and 27 published
  synchronous `yield*` cases pass on ZX, emitted native and portable web.
  All 167 selected synchronous generator and yield cases pass on ZX and web.
  The 691-case ZX sample retains all 652 earlier passes and reaches 673.
  The earlier ZX destructuring sample passed 4,066 of 4,072 cases. All 54
  earlier recoveries and 14 more cases involving uninitialized bindings pass
  on ZX, emitted native and portable web. A subsequent run of 69 focused
  cases passed on all three, including the six remaining nested patterns,
  `for (using x of [x])` and 19 Unicode whitespace cases after RegExp literals.
  All 110 selected published cases passed on ZX and portable web.
  Of the 172 earlier compile failures, 112 passed a separate rerun on all
  three runtimes. A comparison using the same compiler identified 68 adapter
  corrections. Removing the extra `try` block restored function scope for 28
  files and supplying the original Test262 import fixtures resolved 40 more.
  All 552 RegExp cases and one related Proxy case pass on ZX, emitted native
  and portable web, recovering 29 ZX failures and 70 portable failures.
  The published profile retains all 602 files mentioning RegExp on ZX and
  portable web, with 27 constructor cases also verified on emitted native.
  All 123 Date cases pass on ZX, emitted native and portable web. A separate
  27-assertion probe checks the shared `toTemporalInstant` property and receiver
  validation. Two buffer constructor ordering cases and a 72-assertion Node 26
  probe pass on all three runners; 16 additional checks verify ToIndex error
  ordering against the specification where Node 26 differs.
  Computed assignment references reject null bases before key coercion and
  retain the converted key for the write. A 178-assertion specification probe
  passes on all three runners, including inherited descriptor hooks and keys
  that would change on a second conversion. Node 26 still converts compound
  reference keys twice, unlike the current specification and pinned tests.
  All 264 selected assignment files pass on all three runners, recovering 22
  failures from the frozen wider snapshot. The published 6,633-file profile
  also passes on ZX and portable web after these and the class fixes.
  All 317 reference-backed Iterator cases pass on ZX, emitted native and
  portable web, including the 15 failures from the wider snapshot. The other
  75 Iterator files complete their original Test262 assertions on all three
  with matching counts, but Node 26 produces no reference result for them.
  All 220 published files mentioning iterators pass on ZX and portable web.
  All 52 remaining compiler and runtime failures passed focused local reruns
  on ZX, emitted native and portable web. One additional case passed on all
  three when run with its original Script goal. Its `await` shorthand inside
  an arrow in a class static block is invalid in a Module.
  A further 64 reflection and typed-array integrity assertions match Node 26
  on ZX, emitted native and portable web. They cover primitive Reflect targets
  and fixed and tracking views of growable shared buffers. Current Chromium
  also rejects non-extensibility for a tracking view and permits a fixed view.
  The refreshed 902-case public language behavior sample records 899 matches,
  zero mismatches and three unresolved reference/harness cases: Node rejects
  the pinned Base64 trailing-garbage expectation and JSON import type `text`,
  while one global declaration case needs Script global scope instead of a
  function wrapper. These unresolved cases receive no passing credit.
  Relative dynamic imports with options, trailing commas and callable receivers
  pass all 13 reference-backed behavior fixtures on ZX, emitted native and
  portable web. Additional probes cover option access order, repeated failure
  identity, live exports, cycles and concurrent top-level evaluation.
  Remaining work includes:
  - Measure the full wider profile on portable and native before publishing.
  - String errors that have no runtime at hand: BigInt allocation and
    exponent limits in `src/zx/bigint.h`, `zx_collection_insert`, the call
    depth limit.
- [ ] **Harness includes** (`propertyHelper.js`, `compareArray.js`,
  `testTypedArray.js`, `temporalHelpers.js` and others): 8,598 files.
- [ ] **Script scope, negative, async, module and noStrict files.**

## Measuring

`python3 tests/coverage/javascript/refresh.py --sample FILE --limit 6633` writes
the published corpus outside the checkout. The published regression sweep
passed 6,633 / 6,633 locally on ZX and portable web after the import and
Module binding fixes, using explicit strict Script wrappers for Test262. All
13 cases exposed by the former Module wrapper also passed the actual adapter
on ZX, emitted native and portable web.
The wider sample was measured with
scratch scripts under `/mnt/storage/Projects/tmp/ziran-js-wide/`, which are not
part of the repository and go away when this work ends.
