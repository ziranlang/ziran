# Java source on ZX

Ziran checks and links an **experimental Java subset** directly into
[ZX](architecture.md). The resulting program runs without a JVM or JDK.

## Run the example

[Prepare the SDK modules](libgdx.md#prepare-the-sdk), then run
[Catch.java](../examples/gdx/Catch.java). The drop reaches the rectangle
on tick `4` in both the ZX runner and the [native build](architecture.md#native-compilation).

```sh
./ziran build examples/gdx/Catch.java -o build/catch.zx
./ziran run build/catch.zx
./ziran build build/catch.zx --target native -o build/catch
build/catch
```

The [playable game](libgdx.md#play-petal-catch) uses the same class from TSX.
`import { Catch } from "./Catch.java"` links the Java class into the application.
The console entry runs only when you launch the Java file itself. The companion
`Catch.java.d.ts` supplies editor types.

## Open a window

A `public static Object zx_view()` makes the program a window. Use it instead of
`main`. [Main.java](../examples/hello-window/Main.java) is the smallest example.
`ziran.React` supplies `createElement`, `createRoot`, `useState` and `props`,
which takes names and values in turn. This counter draws again after each click:

```java
import ziran.React;

interface Press { void run(Object event); }

interface Component { Object render(); }

public class Counter {
    static Object counter() {
        var count = React.useState(0);
        Press press = event -> count.set((int) count.get() + 1);
        return React.createElement("button",
            React.props("onClick", press), "Count " + count.get());
    }

    public static Object zx_view() {
        Component component = Counter::counter;
        return React.createElement("window",
            React.props("title", "Counter", "w", 320, "h", 200),
            React.createElement("div", React.props("padding", 20),
                React.createRoot(component)));
    }
}
```

The handler and the component are lambdas or method references of an interface
with one method, declared in the program.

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

A `java.bindings` file next to the importing source can also name a compiled
Java library. For example, compile `demo/Client.java` with
`./ziran build demo/Client.java -o build/Client.zx`. In `app/java.bindings`,
write `demo.Client ../build/Client.zx`. A Java entry in `app/` can now use
`import demo.Client;`. Keep the original `demo/Client.java` outside that
entry's source root. A name that resolves to both source and a binding is
ambiguous. Keep the generated `.zx.d.ts` alongside the image.

For named source modules, put `module-info.java` in the directory immediately
above the package tree. Sibling directories on the module source path must
match their module names. For example, `app/module-info.java` can declare
`module app { requires scoring; }` and `scoring/module-info.java` can declare
`module scoring { exports api; }`. An entry in `app/client/Main.java` can
then import `api.Score` from `scoring/api/Score.java`.

The Java compiler reads ordinary and transitive dependencies, exports, opens,
`uses` and `provides`. With a declared service use, `ServiceLoader.load`
can construct source providers using their zero-argument constructors.
The available operations include `iterator` and `findFirst`. Resolution uses
the source tree at build time. The implementation does not load modular JARs,
create runtime layers or handle the full module resolution and reflection APIs.

## Supported subset and differences

- Classes can have fields, initializer blocks, constructors, static and
  instance methods, inheritance and overrides. The Java compiler accepts abstract
  classes and methods. Member classes can be static or have an enclosing
  instance. Local and anonymous classes can capture method locals. Support for
  nested types is limited to the same source file. Interface fields and static
  methods have a separate runtime value. An entry `static void main(String[] args)` receives the
  words of the command line; other classes may have a `main` of their own. Records support components, accessors, and explicit or compact
  canonical constructors. They have no generated `equals`, `hashCode` and `toString`
  yet. Enums can have constructor arguments, members and constants with a body of
  their own. Source lookup does not search a JDK classpath.
- Base classes and interfaces can live in separate files. Use `this.x` for an
  inherited field and `super.step()` to call a base method. A derived constructor
  can start with `super(args)` and otherwise calls `super()` implicitly.
  Constructors and methods can be overloaded by the types of their parameters.
  A class can override single overloads of a library method. A call of another
  overload reaches the library.
  Two source files can refer to each other. They become one module.
- Primitive declarations include `byte`, `short`, `char`, `int`, `float`,
  `double` and `boolean`. Character literals produce a UTF-16 code unit.
  Unicode escapes are translated before comments and tokens. Integer literals
  support octal, binary and hexadecimal notation. Text blocks remove incidental
  indentation and preserve line breaks.
- Local variables can use `var`. Array initializers can nest. Statements include
  `if`, `while`, `do`, basic and enhanced `for`, labeled jumps and `switch`.
  Switch rules can match type patterns with guards, return expressions or use
  `yield` in a block. Switch expressions require a `default`. Assertions are disabled, as in an ordinary
  Java launch. Java flow analysis recognizes assignments on conditional paths,
  on loop exits and in switch arms. It does not implement every rule for
  definite assignment and unassignment.
- With known integer operands, arithmetic narrows intermediate results to
  signed 32 bits, division truncates toward zero and division or remainder by
  zero throws. Float arguments to ordinary methods round to binary32 on entry.
  Compound assignments, mixed numeric expressions and calls across module
  boundaries can differ from Java. `x++` on an `int` does not wrap at 2147483647.
  A `long` keeps all 64 bits in programs that use large values: with constants
  such as `Long.MAX_VALUE`, products, left shifts or `^` of longs, `nextLong` and
  `Double.doubleToLongBits`. In other programs a `long` above 9007199254740991
  stops with an error.
- A number or character in an `Object` keeps its class: `Object o = 1f` prints
  `1.0`, is an instance of `Float` and equals only another `Float`. Collections
  print the elements of their declared type, so `List<Double>` prints `[1.0, 2.0]`.
  Where the declared type is gone, such as in a `Collection<?>` or after
  `Object o = List.of(1.0)`, a whole number prints without its point.
- `System.out` and `System.err` have `print`, `println`, `printf`, `format` and
  `flush`. Floats and doubles print with the digits of the JDK. `String.format`
  writes the numbers of every locale like `Locale.ROOT`.
- The collections of `java.util` are
  [Java source](https://git.waozi.xyz/ziran/java/src/branch/master/library/java/util)
  which the compiler reads like a file of the program: lists, maps, sets, queues,
  their iterators and views, `Collections`, `Arrays.asList`, `Random`, `Optional`,
  `UUID`, the streams of `java.util.stream`, atomic values, locks and the concurrent
  collections. They keep the order of the JDK and throw what it throws. Readers,
  texts, patterns, bit sets and random generators give these streams too.
- `java.util.concurrent` has executors, blocking queues, `CompletableFuture`,
  `ForkJoinPool` and the latches, and `java.math` has `BigInteger` and `BigDecimal`.
  Their threads take turns in one process, so `availableProcessors()` is 1.
- `java.io`, `java.nio` with its buffers, `java.nio.charset`, `java.nio.file` and
  `java.util.zip` with `java.util.jar` are Java source as well. The charsets are
  UTF-8, UTF-16, UTF-32, ISO-8859-1 and US-ASCII. `java.nio.channels` is missing.
- Classes, interfaces and methods can declare type parameters. Simple wildcard
  arguments and raw types use the shared structural type checker. Its constraints
  differ from Java capture conversion and inference. Single-argument overloads
  can select exact parameter types, reference supertypes or boxing conversions.
  Calls can pass trailing arguments to a varargs method.
  Lambdas with zero or more parameters can target an earlier single-method
  interface in the same file. Parameter types come from the interface, and
  explicitly typed parameters must match. Zero- and one-parameter method
  references can target those interfaces. `Integer` supports boxing and
  unboxing. Wrapper caching and full overload resolution remain unsupported.
- Source classes carry qualified markers for casts, `instanceof`, type patterns
  and directly implemented interfaces. This does not cover every pattern scope,
  array type or framework type. Local array accesses check bounds. Simple
  assignments through a local reference array check the allocation type.
  More complex stores, null handling, string identity and class initialization
  can differ from Java. Classes with static initializer blocks defer their
  blocks and ordinary non-final static initializers until active use. Initialization
  across source files, inheritance and initialization failures remain partial.
- Class literals, `getClass()` and `Class.forName()` give one object for each
  class in the whole program, with its names, superclass, enum constants,
  `isInstance`, `isAssignableFrom`, `cast` and `newInstance()`. Lookup by name
  only finds registered types. It cannot load new code. `getAnnotation` gives the
  values of annotations kept at run time: numbers, texts, enums, classes, lists and
  other annotations. Other reflection APIs are unsupported. `getDeclaredField` supports
  reading and setting ordinary instance `int` fields, including blank finals
  after `setAccessible(true)`.
- A main-method `System.gc()` can queue unreachable finalizable objects in a
  single source unit. The pass follows local and static roots through fields
  and arrays. Collection is deferred while cooperative workers are live.
  `System.runFinalization()` invokes each queued finalizer once. This does not
  trace arbitrary closure captures, external modules or every JVM root. The
  application loader retains registered classes for its lifetime. Reclaiming
  a custom loader and unloading its classes are unsupported.
- `System.setOut` can redirect `println` to a `PrintStream` backed by a
  `ByteArrayOutputStream` and restore the console. Other stream APIs are limited.
- Programs can throw the exceptions of the JDK and their own. `catch` takes several
  clauses and several types in one. `instanceof`, `getCause()` and the printed text
  follow the JDK, without its longer messages for `null`. Errors of the engine arrive
  as their Java exception, among them `StackOverflowError` after 4,000 nested calls.
  Try-with-resources closes initialized resources in reverse order.
  `printStackTrace()` prints the exception without the calls.
- Threads take turns on one processor: a thread goes on until it sleeps, waits, joins,
  yields or ends. `Thread` has its states, interrupts, daemon threads and handlers for
  uncaught errors, and a program can extend it. `synchronized`, `wait` with and
  without a time, `notify`, `Lock`, `Condition` and `ReentrantLock` work in any method.
  In a libGDX program the threads go on between the frames, so a thread that loops
  without sleeping or waiting stops the game. A deadlock ends the program with an
  error. Nothing runs in parallel, so a race that the JVM allows may never show.
- `System.getProperty` knows the properties of the system, such as `user.dir`,
  `user.home`, `java.io.tmpdir` and `line.separator`, and those that the program sets.
  `System.getenv(name)` and `System.exit` work. `System.out` and `System.err` are values
  that a method can take as `PrintStream`.
- `java.util.Date` is part of programs that use a library such as libGDX. Its text and
  its fields are in the local time zone.
- An unbound native method throws `UnsatisfiedLinkError` on invocation.
- The Java compiler accepts declarations with annotations, `throws`, `sealed`,
  `transient` and `volatile`. It does not enforce all Java modifier, annotation,
  visibility or checked exception rules. General reflection, Java
  binary loading and most of the Java class library are unsupported.
  Shared checker diagnostics can include TypeScript codes.
- Android public static final `int` and `String` compile-time constants use
  pinned Android 17 / API 37.0 values. For example, importing
  `android.view.View` permits `View.GONE`, and a static import permits `GONE`.
  Fully qualified and package wildcard access are supported too. The C99
  language support retains their declared Java types and needs no Android runtime.
  Android objects, methods, constructors and other fields remain unsupported.
  The [Android API report](https://ziran.run/coverage/android) measures
  constant access separately from Java language compatibility.

## Measure compatibility

The [Java language report](https://ziran.run/coverage/java) lists the Java
SE 21 specification sections with passing, failing and untested examples. Run
`npm run coverage:java` to compare the same source on a reference JDK, the ZX
interpreter, the portable JavaScript interpreter and a native executable. Each
passing case establishes agreement for that example only. Where a case pairs
an executable source with an invalid edit, the JDK and Ziran must also produce
the expected diagnostics for the edit. Thread examples compare observable
results or invariants across schedules without comparing elapsed times.

Module probes compile real descriptors with the JDK module source path and
launch the named main module. For binary evolution cases the runner first builds a client against one
version of a provider. It then compiles a new entry with a changed provider
and passes the new instance to the original client. The JDK uses the retained
`Client.class` and Ziran uses the retained `Client.zx`. This measures calls
across a separately compiled interface. It does not imply support for reading
JVM class files or replacing arbitrary linked code at runtime.

The [libGDX API report](https://ziran.run/coverage/libgdx) compares Java and
TypeScript callers with upstream libGDX. Run `npm run coverage:libgdx` for that
comparison. Both measurements use a JDK for reference results. Applications
compiled to ZX have no JVM dependency.
