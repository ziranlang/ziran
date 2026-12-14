# Java source on ZX

Ziran accepts an **experimental subset of Java source**. The C frontend
reads `.java` files and normalizes declarations and expressions in memory for
the shared class parser, type checker and linker. The output is an ordinary
[ZX program](architecture.md). Compiling or running it requires no JDK, JVM,
Java bytecode or JAR loader.

## Run the example

With the [SDK modules ready](libgdx.md#prepare-the-sdk), try
[Catch.java](../examples/gdx/Catch.java). Its console entry
sets the drop to height 24 and falls four units per tick. The rectangle includes its
top edge at height 8, so each run prints `4`.

```sh
./ziran run examples/gdx/Catch.java
./ziran build examples/gdx/Catch.java -o build/catch.zx
./ziran run build/catch.zx
./ziran build build/catch.zx --target native -o build/catch
build/catch
```

The [playable game](libgdx.md#play-petal-catch) uses the same class from TSX.
`import { Catch } from "./Catch.java"` links the Java class into the application.
The console entry runs only when you launch the Java file itself. The companion
`Catch.java.d.ts` supplies editor types.

For the C translation alone, run `make zx2c` and
`build/zx2c build/catch.zx -o /tmp/catch.c`. See
[native compilation](architecture.md#native-compilation) for link requirements.

## Imports and modules

An explicit import such as `import com.badlogic.gdx.math.Vector2;` selects
an export from a portable module. The SDK reads `java.bindings` in its
module directories. Each row names a qualified class and the C entry that
exports it, or a `.d.ts` file for an interface such as `ApplicationListener`.
An unknown or ambiguous import stops compilation. The framework owns [its import table](https://git.waozi.xyz/ziran/gdx/src/branch/master/java.bindings)
and typed API. A game can also use [these bindings](libgdx.md) from TypeScript,
JavaScript, Lua or C. Other Java programs need no game framework.

Explicit imports can also name other Java source files. For example, a file
at `src/app/Main.java` declaring `package app;` can import `demo.Score`
from `src/demo/Score.java`. That file must declare `package demo;`. The
compiler identifies `src/` by matching the importing package to its directory.
For an unpackaged entry the source root is the directory containing the entry.

A class can use another class in the same package without an import. For
example, `new Score()` in `src/app/Main.java` can select `src/app/Score.java`
when both declare `package app;`. Two files without package declarations can
also share a directory. Explicit imports take priority over sibling files.
Ziran looks up referenced type names and static qualifiers, so an unrelated
source file in the directory stays out of the build. Only the entry file's
`main` runs.

## Supported subset and differences

- Each file can declare a package, classes and interfaces. Imports from other
  packages must name a type. Wildcard imports and classpath search are unsupported.
  Classes can have fields, constructors, static and instance methods, inheritance
  and overrides. A `static void main(String[] args)` entry receives an empty array.
- Base classes and interfaces can live in their own files. Use `this.x` for an
  inherited field and `super.step()` to call a base method. A derived constructor
  can start with `super(args)` and otherwise calls `super()` implicitly.
- The initial subset includes `int`, `float`, `double`, `boolean`, `String`,
  object references, one-dimensional array allocation and indexing, conditions,
  `while`, basic `for` loops and `System.out.println(value)`.
- Local and field initializers, simple assignments to bare names and returns
  narrow `int` to signed 32 bits and round `float` to binary32. Intermediate
  expressions use ZX numbers. Integer division, compound assignments, casts,
  overflow between operations and division by zero can differ from Java.
- Objects keep reference identity. Strings and arrays use ZX semantics.
  Array bounds, null handling and static initialization can differ from Java.
  `throw`, a single `catch (Exception e)` or `catch (RuntimeException e)` and
  `finally` use ZX exceptions. Catch clauses do not filter by Java subtype.
- Access modifiers and `final` do not enforce Java visibility or immutability.
  Source overloads, generics, checked exceptions, threads, reflection, the
  general Java class library and Android Java APIs are outside this subset.
  Shared diagnostics map generated tokens to the original Java source and
  can include TypeScript diagnostic codes. Successful compilation alone does not establish Java parity.

## Measure compatibility

The [Java language report](https://ziran-lang.org/coverage/java) lists the Java
SE 21 specification sections with passing, failing and untested examples. Run
`npm run coverage:java` to compare the same source on a reference JDK, the ZX
interpreter, the portable JavaScript interpreter and a native executable. Each
passing case establishes agreement for that example only.

The [libGDX API report](https://ziran-lang.org/coverage/libgdx) compares Java and
TypeScript callers with upstream libGDX. Run `npm run coverage:libgdx` for that
comparison. Both measurements use a JDK for reference results. Applications
compiled to ZX have no JVM dependency.
