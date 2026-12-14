# Python on ZX

Ziran compiles `.py` source files into ordinary ZX images. The Python frontend is experimental. Put CPython 3.13 on `PATH` as `python3` for compilation. Saved images and native executables run without Python, Cython or a Python environment.

## Run a program

Save this as `main.py`.

```python
def squares(limit):
    return [n * n for n in range(limit) if n % 2]

if __name__ == '__main__':
    print(squares(8))
```

From the SDK checkout, run the program directly or save an image and reopen it.

```sh
./ziran check main.py
./ziran run main.py
./ziran build main.py --target zx -o build/squares.zx
./ziran run build/squares.zx
```

Both runs print `[1, 9, 25, 49]`. The entry runs the module body once. A function named `main` runs only when Python code calls it. Directory discovery recognizes `main.py`, `app.py` and `index.py`.

## Imports and execution

Use `import helper` or `from helper import scale` for a sibling `helper.py`. Use `from ziran.i18n.i18n import createI18n` to import the `i18n` entry of a locked `ziran/i18n` package. The usual [package workflow](packaging.md) applies. The linker resolves these imports while building the image.

CPython supplies the abstract syntax tree and validates the source without running the program. The [C frontend](../src/compiler/python/parser.c) translates Python operations, functions and control flow into the shared dynamic syntax tree. The linker includes the required operations in the image. There is no runtime source evaluation.

## Scope and limits

The [coverage report](https://ziran-lang.org/coverage/python) compares selected behaviors for each statement, expression, pattern and operator in the Python 3.13 abstract grammar. Open the [example programs](../tests/coverage/python/programs) to see the exact inputs. The suite covers recursion, closures, argument binding, generators, comprehensions, class instances, exceptions, pattern matching and asynchronous iteration, among other cases.

- Imports support sibling modules, explicit Ziran package entries, selected `math` operations and `asyncio.run` for the supported coroutine operations. Python packages, the full standard library, CPython extensions and dynamic imports are outside this profile.
- Classes support bound instance methods and single inheritance. Multiple inheritance, metaclasses, class decorators and the complete descriptor protocol are unsupported.
- Numbers use ZX numbers and large integers use BigInt operations. Integer and floating-point type distinctions, identity, formatting and conversions can differ from CPython. Complex numbers and byte literals are unsupported.
- Container methods, slicing, exceptions and pattern matching cover selected forms. Examples of limitations include slice assignment, exception chaining, positional class patterns and mapping rest captures. Annotations do not enforce types. Some unsupported operations fail at runtime or produce different results.

Run `npm run coverage:python -- --require-complete` to reproduce the syntax inventory comparison. A passing inventory does not establish Python conformance.
