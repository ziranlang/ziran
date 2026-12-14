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

Imports can also name other Java source files. For example, a file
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
`main` runs. Qualified source names and package wildcard imports use the same
directory layout. A static import can bring a named member or all simple
static fields and methods of a source class into scope. Binding tables still
require explicit type imports.

## Supported subset and differences

- Classes can have fields, initializer blocks, constructors, static and
  instance methods, inheritance and overrides. The frontend accepts abstract
  classes and methods. An entry `static void main(String[] args)` receives an
  empty array. Source lookup does not search a JDK classpath.
- Base classes and interfaces can live in separate files. Use `this.x` for an
  inherited field and `super.step()` to call a base method. A derived constructor
  can start with `super(args)` and otherwise calls `super()` implicitly.
- Primitive declarations include `byte`, `short`, `char`, `int`, `float`,
  `double` and `boolean`. Character literals produce a UTF-16 code unit.
  Unicode escapes are translated before comments and tokens. Integer literals
  support octal, binary and hexadecimal notation. Text blocks remove incidental
  indentation and preserve line breaks.
- Local variables can use `var`. Array initializers can nest. Statements include
  `if`, `while`, `do`, basic and enhanced `for`, labeled jumps and `switch`.
  Switch rules can return expressions or use `yield` in a block. Switch
  expressions require a `default`. Assertions are disabled, as in an ordinary
  Java launch. Java flow analysis recognizes assignments on conditional paths,
  on loop exits and in switch arms. It does not implement every rule for
  definite assignment and unassignment.
- With known integer operands, arithmetic narrows intermediate results to
  signed 32 bits, division truncates toward zero and division or remainder by
  zero throws. Float arguments to ordinary methods round to binary32 on entry.
  Compound assignments, mixed numeric expressions and calls across module
  boundaries can differ from Java. `System.out.println(value)` uses ZX output.
- Classes, interfaces and methods can declare type parameters. Simple wildcard
  arguments and raw types use the shared structural type checker. Its constraints
  differ from Java capture conversion and inference. Overloads select an exact
  single parameter type. Calls can pass trailing arguments to a varargs method.
  Zero- and one-parameter lambdas and method references can target an earlier
  single-method interface in the same file. `Integer` supports boxing and
  unboxing. Wrapper caching and full overload resolution remain unsupported.
- Source classes carry qualified markers for casts, `instanceof`, type patterns
  and directly implemented interfaces. This does not cover every pattern scope,
  array type or framework type. Local array accesses check bounds. Array stores,
  null handling, string identity and class initialization can differ from Java.
  `throw`, a single `catch (Exception e)` or `catch (RuntimeException e)` and
  `finally` use ZX exceptions. Catch clauses do not filter by Java subtype.
- The frontend accepts declarations with annotations, `throws`, `sealed`,
  `transient` and `volatile`. It does not enforce all Java modifier, annotation,
  visibility or checked exception rules. Threads, general reflection, Java
  binary loading, the general Java class library and Android APIs are unsupported.
  Shared checker diagnostics can include TypeScript codes.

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
