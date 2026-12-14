# Android

`python3 tests/coverage/android/run.py` inventories the public API surface of
the pinned Android SDK platform from the installed `android.jar` and reports
coverage against Ziran honestly.

- Pinned artifact: Android 17 (API 37.0), platform directory `android-37.0`,
  platform revision 2, android.jar sha256
  `bf1b4387cc7ca94fc6ef684f040d9d16fbf16248e181819f020736ea2053f177`
  (43,044,472 bytes).  The runner resolves `$ANDROID_SDK_ROOT`,
  `$ANDROID_HOME`, then `~/Android/Sdk`, and refuses any other jar: bytes
  that do not match the pin exit non-zero with no report.
- The scanner is pure Python (standard library only).  It decodes every class
  file in the jar (constant pool, member tables, descriptors) without
  initializing classes or touching a JVM.  It counts public and protected
  types, constructors, methods and fields.  Synthetic members, bridge
  methods, `<clinit>` and the five package-private annotation stubs shipped
  in the jar are not public API and stay uncounted.
- Metric semantics: `total` counts inventoried (successfully decoded) API
  elements.  `verified` counts only Android public API behavior probed
  against the Ziran runtime; this suite defines no probes yet, so `verified`
  is 0 and `missing` equals `total`.  Jar identity and decode results are
  reported separately as `details.inventory_integrity`, never blended into
  the coverage counts.

Current inventory: 6435 types, 5645 constructors, 54641 methods and 32797
fields - 99518 elements across 299 packages in 6440 class files.

Scanner cross-validation used before trusting these numbers:

- JDK reflection over a `URLClassLoader` on the jar agrees with the decoded
  member tables for every class the JVM actually loads from the jar.  The
  6206 loadable classes match exactly, per kind.
- For names the JVM delegates to the host JDK (`java.*`, `javax.*`,
  `org.xml.*`, `org.w3c.*`) reflection and classpath `javap` silently measure
  the host JDK, not this jar.  The scanner reads jar bytes directly; `javap`
  on extracted class files (for example `java.io.InvalidObjectException`,
  which has 1 constructor in the jar) confirms the decoded tables.  The 17
  prohibited-package classes the JVM refuses to load are likewise counted
  from their real bytes.

`--refresh-pin` recomputes the hash and reference counts from the installed
jar after an explicit platform bump in `pin.json`; it refuses to pin a jar
that fails decode validation.
