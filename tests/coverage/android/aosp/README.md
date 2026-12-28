# Android 17 host references

Use Google’s [SDK Sources for API 37.0 revision 2](https://dl.google.com/android/repository/source-37.0_r02.zip)
at `~/.cache/ziran/android/source-37.0_r02.zip` and the platform in
[`../pin.json`](../pin.json). The reference builder verifies both SHA-256
hashes before compilation. Use JDK 21. No source archive or Android framework
classes are distributed with the tests.

`reference.py` selects self-contained static methods and initializers by exact
line range in the pinned sources. It supplies enclosing classes and removes
parameter annotations. The executable bodies come from the archive. The three
synthetic fixtures compile separately against `android.jar`. The host JVM loads
only the generated classes and its own Java runtime. The check inspects class
origins and resolves each framework member descriptor in both sets of classes.
It never acquires a Bluetooth adapter or creates a UI.

For a standalone reference check run `python3 -m unittest discover -s tests/coverage/android/aosp`.
These host checks cover selected framework logic. They do not exercise device
services, ART, class initialization of the complete framework, or a Moto build.
