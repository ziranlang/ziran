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
- Declarations support `int`, `float`, `double`, `boolean`, `String` and object
  references. Local variables can use `var`. Integer literals support octal,
  binary and hexadecimal notation. Character literals produce a UTF-16 code
  unit. Text blocks remove incidental indentation and preserve line breaks.
- Use `if`, `while`, `do` and basic `for` loops, including labeled jumps.
  One-dimensional arrays support initializers, indexing and enhanced `for`.
  A `switch` statement accepts literal labels. A `switch` expression can use
  arrow arms with expression results and a required `default`.
- When the operand types are known, integer arithmetic narrows intermediate
  results to signed 32 bits. Integer division truncates toward zero. Numeric
  casts include `byte`, `short`, `char` and `int`. Float arguments to ordinary
  methods round to binary32 on entry. Division by zero, compound assignments,
  mixed numeric expressions and calls across module boundaries can differ
  from Java. `System.out.println(value)` prints through the shared ZX output.
- A class can declare unbounded type parameters and use explicit, non-nested
  type arguments. Overloads in the current class can select an exact single
  parameter type. A single-parameter expression lambda can target an earlier
  single-method interface in the same file. The compiler can box integer
  values into `Integer` references. Wrapper caching, the general Java class
  library and full overload resolution are outside the subset.
- Java source classes carry their qualified names on ZX records for class
  `instanceof` checks. Interface and framework type tests are unsupported.
  Local array accesses check bounds. Other array accesses, null handling,
  string identity and static initialization can differ from Java. `throw`,
  a single `catch (Exception e)` or `catch (RuntimeException e)` and `finally`
  use ZX exceptions. Catch clauses do not filter by Java subtype.
- Access modifiers and `final` do not enforce Java visibility or immutability.
  Checked exceptions, threads, reflection and Android Java APIs are unsupported.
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
