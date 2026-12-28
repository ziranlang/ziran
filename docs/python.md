# Python on ZX

Ziran compiles `.py` source files into ordinary ZX images. Python support is experimental. Put CPython 3.13 on `PATH` as `python3` for compilation. Saved images and native executables run without Python, Cython or a Python environment.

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

## Open a window

A top-level function named `zx_view` makes the program a window. The module body runs once, before the first picture. [main.py](../examples/hello-window/main.py) is the smallest example. This counter keeps React state, so each click draws the window again:

```python
from types import SimpleNamespace as props

from ziran.react import createElement, createRoot, useState


def counter():
    count, set_count = useState(0)
    return createElement("button", props(onClick=lambda event: set_count(count + 1)), f"Count {count}")


def zx_view():
    return createElement("window", props(title="Counter", w=320, h=200),
                         createElement("div", props(padding=20), createRoot(counter)))
```

Pass properties as an object such as `SimpleNamespace`; React ignores the entries of a `dict`. Event handlers take the event as their argument. As in React, changing a global variable does not redraw the window. `zx_view` cannot be `async` or take arguments.

## Imports and execution

Use `import helper` or `from helper import scale` for a sibling `helper.py` or a portable C99 `helper.c` that publishes exports with `zxv_export`. When both files exist, the Python source takes precedence. Use `from ziran.i18n.i18n import createI18n` to import the `i18n` entry of a locked `ziran/i18n` package. The usual [package workflow](packaging.md) applies. The linker resolves these imports while building the image.

CPython supplies the abstract syntax tree and validates the source without running the program. The [C parser](https://git.waozi.xyz/ziran/ziran-compiler/src/branch/master/frontends/python/parser.c) translates Python operations, functions and control flow into the shared dynamic syntax tree. The linker includes the required operations in the image. There is no runtime source evaluation.

When a program inspects `__code__`, `gi_code` or code fields, the compiler
asks CPython for code metadata for the linked Python sources. Saved images
carry the argument and closure names, constants, byte strings, exception
tables and source positions as data. `co_lines()` and `co_positions()` return
independent iterators. Linked functions execute ZX instructions. The image
uses source paths relative to the entry directory. Executing CPython bytecode,
replacing function bodies and constructing arbitrary code objects are unsupported.

Linked Python functions expose `__closure__` in `co_freevars` order. Functions
that capture the same binding share a cell. Writing `cell_contents` updates the
captured variable, and a `nonlocal` assignment updates the cell. Deleting the
contents empties the cell. Reading an empty cell raises `ValueError`.
`types.CellType()` creates a separate empty cell and `types.CellType(value)`
creates one with a value.

`sys.flags` records the isolated Python startup settings as a read-only tuple.
The compiler reads these fields from its CPython parser. The parser disables
site initialization for itself. The linked application supplies the site
builtins, so its `no_site` field is zero. `gil` is available by name on
Python 3.13 and does not occupy a tuple slot.

`sys.abiflags`, `sys.api_version` and `sys.platlibdir` describe the Python
installation used for compilation. They do not imply support for loading
CPython binary extensions. `sys.dont_write_bytecode` and `sys.pycache_prefix`
can be reassigned without changing the startup tuple. ZX images do not write
Python bytecode caches.

`sys.addaudithook(hook)` registers callbacks in order. `sys.audit(event, *args)`
passes the event name and a shared argument tuple to each hook. A raised
exception stops delivery. Registration itself emits `sys.addaudithook`.
An existing hook can reject registration by raising an `Exception`, which
registration suppresses. Other `BaseException` subclasses propagate.

Linked programs also emit `sys._getframe` on successful frame lookup and
`builtins.input` before reading a line. The frontend implements only these
automatic events and registration. File access, imports and other operations
do not emit the full CPython event set. Hooks provide no security boundary.

`sys.setrecursionlimit()` sets the limit for synchronous calls in linked
Python functions, methods, lambdas, class bodies and generator resumes.
Suspended generators do not count against the limit. Setting a limit at or
below the current depth raises `RecursionError` and preserves the old limit.
`sys.getrecursionlimit()` returns the current setting, initially 1,000.
Native stack limits still apply. This depth excludes event loop internals
and suspended coroutine frames.

Synchronous generators expose `gi_running`, `gi_suspended`, `gi_yieldfrom`
and `gi_frame`. The frame keeps its identity across yields and reports the
line of suspension. Its `f_back` points to the caller during execution and
clears while suspended. Closing or exhausting the generator clears `gi_frame`.

`inspect.iscoroutinefunction()` and `asyncio.iscoroutinefunction()` recognize
async functions, bound methods and `functools.partial` wrappers without
calling them. Async generators return false. Use `inspect.markcoroutinefunction()`
to mark a synchronous wrapper that returns a coroutine. The asyncio predicate
also recognizes its legacy marker. `functools.partialmethod` is unsupported.

Coroutines created by linked `async def` functions expose `cr_code` and
`cr_origin`. Use `sys.set_coroutine_origin_tracking_depth()` to record the
calling Python source locations, innermost first. The depth starts at zero.
`sys.get_coroutine_origin_tracking_depth()` returns the current setting.
Changing the depth leaves previously created coroutines unchanged. The
record covers linked Python callers. Native event loop internals have no
CPython library frames.

Repeated builds can reuse CPython’s syntax tree for each unchanged file in the project cache. The key covers the source bytes, grammar driver and installed Python executable’s path, size, change time and file identity on POSIX. Source with parser warnings or errors and unsaved edits stay out of the cache. Compilation still requires `python3` on `PATH`.

On Linux, `./ziran run file.py` can also reuse a verified image for an unchanged standalone script. This includes direct imports of sibling Python files and standard library modules linked from fixed C99 paths in the SDK. Ziran checks the compiler, Python interpreter and SDK location, then compares the contents of the script, imported files and included headers. The launch records the image's digest on the first checked run and later launches of the same image skip the checks. Imports that require a package search, native providers, separate UI hosts and embedded resources require a fresh link.

## Portable library imports

The compiler links each import to its [C99 package](../modules/README.md). `ziran/python` supplies intrinsic buffers, built-in streams, JSON strings, exceptions and Python argument handling. Library packages own their public signatures, types and errors. They call shared Ziran modules for reusable operations.

[NumPy](https://git.waozi.xyz/ziran/numpy) uses `math` for dense linear algebra, `statistics` for covariance, `time` for Gregorian dates and `bytes` for floating-point storage. The same kernels serve the Python `statistics`, `datetime` and `struct` adapters. The `re` adapter translates Python flags and errors around the `text` matching engine.

For example, `csv.reader` uses the shared CSV parser. `zlib` and `gzip` use the ZIP module’s DEFLATE codec. Integer seeds in `random` initialize MT19937. `calendar` shares Gregorian arithmetic with `datetime` and returns numeric weekdays. `html.escape`, `keyword`, `genericpath.commonprefix`, `stat` and `_stat` provide portable text, path and file-mode operations.

```python
import csv
import gzip

rows = csv.reader(['name,count', '"red, blue",2'])
print(list(rows))
print(list(gzip.decompress(gzip.compress(b'ZX', mtime=0))))
```

`dataclasses.dataclass` builds an initializer from annotated fields. It supports
single inheritance, keyword-only fields, default factories, `InitVar`,
`__post_init__`, comparisons, frozen fields and generated `__match_args__`.
`fields()`, `replace()`, `asdict()` and `astuple()` use the same field records.
`ClassVar` entries stay out of the constructor and field list.

```python
from dataclasses import dataclass, field, replace
from typing import ClassVar

@dataclass
class Order:
    currency: ClassVar[str] = 'USD'
    number: int
    items: list[str] = field(default_factory=list)

order = Order(4, ['tea'])
match replace(order, number=5):
    case Order(number, [item]):
        print(number, item)  # 5 tea
```

`types.MappingProxyType` exposes a live, read-only view of a dictionary.
`types.SimpleNamespace` shares its attributes with `__dict__`. `typing.get_args`
and `typing.get_origin` inspect built-in generics, unions and selected typing
forms. `get_type_hints` supports evaluated annotations and simple names in
explicit namespaces. It cannot evaluate arbitrary strings. These runtime
operations do not enforce annotations. Slots restrict assignments on supported
dataclasses. Native slot layout and weak references remain unsupported.

Type parameters in `class Entry[K, V = str]` and `def first[T](items: list[T])`
are local to the definition. Function argument defaults use the enclosing
scope. A `type` statement creates a `TypeAliasType`. Reading `__value__`
evaluates its expression and caches a successful result. Bounds and type
parameter defaults are also lazy. For example, the class below can be defined
after the alias.

```python
type Rows[T] = list[tuple[Key, T]]

class Key:
    pass

print(Rows.__value__.__args__[0].__args__[0] is Key)  # True
```

Generic classes accept positional type arguments and defaults. Nested aliases
substitute type variables in order of first appearance. Variadic specialization
and arbitrary forward-reference expressions in strings remain incomplete.

`enum.Enum` supports class definitions and the functional API. Name and
value lookup return the same member for aliases. Iteration omits aliases,
while `__members__` includes them. Members support `auto()`, `@unique`,
`_missing_`, `_add_alias_` and `_add_value_alias_`. Integer and string mixins,
flag combinations and custom member allocation remain unsupported.

`pprint.pformat()` returns formatted text. `pprint.pp()` preserves dictionary
order by default, while `pprint.pprint()` sorts keys. `PrettyPrinter` accepts
an output stream, line width, depth limit and indentation. Formatting handles
recursive containers, dataclass fields and simple namespaces. Custom display
hooks and specialized container layouts remain incomplete.

`configparser.ConfigParser` reads INI text, dictionaries, streams and files.
Section views share edits with the parser. Default values, basic and extended
interpolation, custom converters and multiline values also work through those
views. Use `RawConfigParser` to read literal values. Custom dictionary classes
and user-defined interpolation hooks remain unsupported.

`tomllib.loads()` accepts TOML text and `tomllib.load()` reads UTF-8 from a
binary stream. Dotted keys, inline tables and arrays of tables produce nested
dictionaries and lists. Dates and times use the same `datetime` module as a
direct Python import. Pass `parse_float` to control decimal conversion.

`ipaddress` parses IPv4 and IPv6 addresses, interfaces and networks from
text, integers and packed bytes. Network iteration, `hosts()` and `subnets()`
produce addresses or networks on demand. `summarize_address_range()` and
`collapse_addresses()` work on integer bounds, including IPv6 ranges larger
than the machine word size. Use `strict=False` to clear host bits when
constructing a network. Address objects as dictionary keys and custom
subclasses remain incomplete.

`_statistics._normal_dist_inv_cdf` uses the same inverse normal calculation
as `statistics.NormalDist`. `_py_abc.ABCMeta` uses the same abstract method
checks as `abc.ABCMeta` and keeps separate virtual subclass registrations
and cache tokens.

`collections.abc` and `_collections_abc` share the same classes. Use
`isinstance` and `issubclass` to check collection protocols. Inheriting
from `Sequence` supplies iteration, reverse iteration, membership, `index`
and `count` once a class provides `__getitem__` and `__len__`. Registering
a virtual subclass affects the checks without adding methods to that class.
Dictionary views reflect changes to their mapping. Custom iterators can
return themselves from `__iter__` and raise `StopIteration` in `__next__`.
Multiple inheritance and the full set of asynchronous and set mixins remain
unsupported.

Built-in iterators keep a stable type for each collection kind. For example,
`type(iter([])).__name__` is `"list_iterator"`, and separate list iterators
share that type. Iterators return themselves from `iter`, retain their position
and satisfy the `collections.abc.Iterator` protocol.

```python
items = iter([3, 4])
print(type(items).__name__)  # list_iterator
print(iter(items) is items, next(items), list(items))  # True 3 [4]
```

`time.gmtime()` converts timestamps to UTC for years 1 through 9999.
`time.struct_time` exposes nine tuple elements plus `tm_zone` and
`tm_gmtoff` as named attributes. Pass an explicit tuple to `time.strftime()`.
`time.strptime()` and `_strptime` handle English month and weekday names,
ISO week dates, UTC, GMT and numeric offsets. `time.ctime()` uses the host's
local time. The wall clock has millisecond resolution, including when
`time.time_ns()` returns a count in nanoseconds. Other locales, `sleep()`
and monotonic clocks remain unsupported.

`float()` accepts signed infinity and NaN spellings, Unicode decimal digits
and underscores between digits. Invalid numeric strings raise `ValueError`.

`gettext.GNUTranslations(fp)` reads a binary GNU message catalog from a
stream. Both byte orders are supported. `gettext()`, `pgettext()`,
`ngettext()` and `npgettext()` use the catalog's character set, context and
plural rules. `NullTranslations` returns the original messages. Load the
catalog explicitly. System catalog discovery and global installation are
unsupported.

`sched.scheduler(timefunc, delayfunc)` accepts a clock and a delay function.
The heap orders events by time, priority and insertion sequence. Callbacks
can schedule or cancel events, and `run(blocking=False)` returns the delay
until the next event. The default monotonic clock and sleep functions and
cross-thread scheduling are unsupported. Saved built-in methods such as
`items.append` retain their receiver when used as callbacks.

`print()` writes each argument, separator and ending separately when a
file is supplied or `contextlib.redirect_stdout()` is active. A redirected
stream can be nested and reused. `flush=True` calls the destination's
`flush()` method. Direct console output requires a newline ending.

`xml.etree.ElementTree` builds, searches and serializes XML trees. Use
`XMLPullParser` to read events as input arrives or `iterparse()` to read a
file in chunks. `_elementtree` shares the same element and parser types.
`xml.parsers.expat` and `pyexpat` expose callbacks for elements, character
data, comments, processing instructions and namespace bindings. The parser
accepts text and UTF-8 bytes. It does not resolve external resources.
DTD subsets, full XPath, canonicalization and other XML encodings remain
unsupported. `bytes.join()` accepts bytes, byte arrays and memory views.

`xml.sax` reads text and UTF-8 byte streams with the built-in Expat driver.
Use `parseString()` for a document in memory or `make_parser()` and `feed()`
for chunks. Handlers receive element, namespace, character and lexical events.
Locators report the current line and column. `SAXParseException` retains the
error location after the input closes. `xml.sax.saxutils.XMLGenerator` writes
to text and byte streams. Third-party SAX drivers are unsupported.

`wsgiref.util` builds request URIs from WSGI environment dictionaries,
shifts path segments into `SCRIPT_NAME` and wraps file streams for iteration.
`wsgiref.headers.Headers` keeps duplicate response headers in order and
shares updates with the original list. `bytes(headers)` encodes the fields
as Latin-1 with CRLF line endings. Server and handler classes remain
unsupported.

`xmlrpc.client.dumps()` and `loads()` exchange XML-RPC calls, responses
and faults. Feed partial messages to the parser returned by `getparser()`.
`use_builtin_types=True` decodes binary values and dates as `bytes` and
`datetime` objects. `xmlrpc.client.DateTime` uses local time for numeric
timestamps and accepts tuples with six date and time fields. Whole-valued
floats can serialize as integers. The message codec does not implement HTTP
transport or remote proxies.

`plistlib` reads and writes XML and binary property lists. The binary format
preserves repeated containers, cycles and `UID` values. `aware_datetime=True`
normalizes dates to UTC. Whole-valued floats can serialize as integers.
Property lists are buffered in memory.

`uuid.UUID` converts hexadecimal strings, integers, six-field tuples and
16-byte values. Use `bytes_le` when the first three fields use little-endian
byte order. The four namespace constants and `SafeUUID` are available.
`uuid3` and `uuid5` hash the namespace and a byte string or UTF-8 text name.
`uuid4()` uses 16 bytes from the host random source and sets the RFC 4122
variant and version bits. Time-based UUID generation and hardware address lookup
remain unsupported.

`secrets` uses `random.SystemRandom` for sequence choices, bounded integers and
byte, hexadecimal and URL-safe tokens. The token functions default to 32 bytes
of entropy. `randbits` supports up to 53 bits and `randbelow` accepts positive
bounds up to 2⁵³. Both reject requests that exceed exact integer precision.
The host must provide a random source. `secrets.compare_digest` is the same
function as `hmac.compare_digest`.

`hashlib` and `hmac` support MD5, SHA-1, SHA-224, SHA-256, SHA-384 and SHA-512
through the shared C99 crypto routines. Hashes accept incremental buffer updates,
independent copies and repeated binary or hexadecimal digests. `file_digest`
accepts binary streams and digest factories. `_hashlib`, `_md5`, `_sha1` and
`_sha2` expose the corresponding constructors. `compare_digest` examines all
bytes or ASCII characters. Timing guarantees across runtimes are unverified.
`usedforsecurity` does not select a host cryptographic policy. SHA-3, SHAKE,
BLAKE2 and key derivation are outside this implementation.

`zipfile.ZipFile` reads and writes stored and DEFLATE members on seekable
streams and file paths. `ZipInfo` exposes member metadata. `zipfile.Path`
can list implicit directories and read their contents. `zipapp` packages
directories and copies existing archives with an optional interpreter line.
`str.splitlines()` recognizes Unicode line separators. The bytes method
splits only at CR, LF and CRLF.

Members are buffered in memory. ZIP64, encryption, extraction to disk,
bytecode compilation and compression methods beyond DEFLATE remain
unsupported. Compare decoded contents and CRCs across compressors, since
valid DEFLATE streams can encode the same bytes differently.

`zipimport.zipimporter` accepts a ZIP file or a path inside it. Use
`is_package()` to distinguish packages from modules, `get_source()` to read
UTF-8 source and `get_data()` for raw member bytes. Call `invalidate_caches()`
after replacing the archive. The reader does not execute archive members.

`tarfile.open()` reads and writes USTAR, GNU and PAX archives, including
long paths, UTF-8 metadata and gzip compression. Use `getmembers()` to
inspect entries and `extractfile()` to read a member or resolve a link
inside the archive. Append mode accepts uncompressed archives. Archives
are buffered in memory. Sparse files, streaming modes, extraction to disk
and other compression formats remain unsupported.

`shutil` copies streams, files and directory trees on the portable
filesystem. Use `ignore_patterns()` to exclude names from `copytree()`.
`copy()` preserves permission bits. `move()` renames entries within the
filesystem, and `rmtree()` removes a directory without following symlinks.
Preserving owner and timestamp metadata, cross-device moves and custom
removal error handlers remain unsupported.

`wave.open()` reads PCM data and writes RIFF/WAVE streams with sample widths
of one to four bytes. Use `readframes()` and `setpos()` with frame numbers,
including on multichannel recordings. The reader also recognizes the PCM
subtype in extensible WAVE headers. Opening a stream leaves its ownership
with the caller. Compressed audio and marker operations remain unsupported.

Use `pickle.dumps()` and `pickle.loads()` for binary data or `dump()` and
`load()` with a binary stream. `pickle` and `_pickle` share the same readers
and writers. Protocols 3 through 5 support numbers, strings, bytes, lists,
tuples and dictionaries. Sets require protocol 4 or later and byte arrays
require protocol 5. Shared containers and cycles retain their identity.
`pickletools.genops()` yields the opcode, argument and byte position.

Use only trusted pickle input. Custom classes, global lookups, reduction
callbacks and out-of-band buffers are unsupported. Whole-valued floats
can serialize as integers because ZX uses a common number representation.
Equal strings can share a memo entry even when CPython stores them separately.

To create a portable database, use `dbm.dumb.open(path, 'c')`. The `r`, `w`,
`c` and `n` flags select read-only access, updates, creation if missing and
replacement. Keys and values are bytes. The reader accepts the Latin-1
index entries written by `dbm.dumb`, with quoted keys and pairs of offsets
and lengths. `dbm.whichdb()` identifies existing files. `dbm.open()` and
`shelve.open()` can reopen a `dbm.dumb` database. Other storage engines,
including CPython 3.13's default SQLite backend, are unsupported.

Wrap a byte mapping or an open database in `shelve.Shelf` to store pickled
values under string keys. Only open trusted shelves. With `writeback=True`,
`sync()` and `close()` save in-place changes to cached values.

`decimal.Decimal` keeps an integer coefficient, a sign and a decimal exponent.
Use strings when trailing zeros matter. `Decimal.from_float()` preserves
the exact binary value. `Fraction(value)` and `Fraction.from_decimal(value)`
convert a finite decimal to an exact ratio. `math.trunc()` honors `__trunc__`.

```python
from decimal import Decimal, ROUND_HALF_UP, localcontext

with localcontext(prec=8, rounding=ROUND_HALF_UP):
    total = Decimal('2.25') * Decimal('1.10')
    print(total.quantize(Decimal('0.01')))  # 2.48
```

`decimal` and `_decimal` share a context. `_pydecimal` has its own context.
Nested `localcontext()` blocks restore precision, rounding, flags and traps
on exit. Contexts are module-local. Isolation between concurrent tasks,
non-integral powers, transcendental functions, the full set of signal
subclasses and locale-aware formatting remain unsupported.

`fractions.Fraction` stores normalized ratios of integers. Pass a string to
preserve a decimal value exactly. Passing a float instead captures its binary
value. `cmath` accepts numeric objects and respects signed zero when choosing
the side of a complex branch cut.

```python
from fractions import Fraction
from cmath import sqrt

print(Fraction('0.1') + Fraction(1, 5))  # 3/10
print(sqrt(complex(-4, -0.0)))          # -2j
```

`array.array` stores elements using the pinned Linux widths and little-endian
byte order on every target. Use `tobytes()` and `frombytes()` to exchange raw
bytes. `byteswap()` reverses the bytes within each element. Native buffer
addresses and typed `memoryview` exports from arrays remain unsupported.

Bytes, lists and tuples compare element by element. `sorted()` and `list.sort()`
call `key` once for each input and preserve the order of equal keys, including
when `reverse=True`.

`bytes.fromhex` and `bytearray.fromhex` decode hexadecimal pairs with optional
ASCII whitespace between pairs and report the position of invalid input.
`bytes`, `bytearray` and `memoryview` support `hex(sep, bytes_per_sep)`.
Positive group sizes count from the right, negative sizes from the left.
`bytearray` accepts an integer length or an iterable of bytes. Slice assignment
supports overlapping data and negative steps. A live `memoryview` allows
same-size replacement and prevents resizing. Views share byte storage,
including for reversed and strided slices. Use `release()`
or a `with` statement for each live view before resizing a bytearray. Codecs
accept contiguous views. Other element formats and multidimensional casts are
unsupported. Class definitions support `@staticmethod`, `@classmethod`,
`@property` and matching property setters.

These libraries implement subsets of the Python APIs. `PIL.Image` supports in-memory L, LA, RGB and RGBA pixels. `yaml.safe_load` reads nested block and flow collections and basic scalars. Tags, anchors and aliases are unsupported. The [comparison programs](../tests/coverage/python/programs) show the specific calls measured against CPython.

`socket.makefile()` wraps a connected socket in a binary or text stream.
Use `makefile('rwb', 0)` for unbuffered `SocketIO`. Closing the socket keeps
its descriptor open until the last file closes. Direct calls to inherited
`io.RawIOBase` methods use the subclass's `readinto`, `seek` and `flush` hooks.

Use `socketserver.UnixStreamServer` or `UnixDatagramServer` with an abstract
Unix address. Pass `b''` to let the provider choose a private address, then
connect to `server.server_address`. Each `handle_request()` waits for one
request or the server's `timeout`. Stream handlers use `rfile` and `wfile`.
Datagram handlers send the contents of `wfile` back as one packet. Threaded
and forking servers, `serve_forever()` and request socket timeouts are
unsupported.

`poplib.POP3`, `smtplib.SMTP` and `smtplib.LMTP` can exchange commands over
connected socket pairs. Supply the connected socket through `_create_socket`
for POP3 or `_get_socket` for SMTP, and pass `local_hostname` for SMTP greetings.
`email.utils.parseaddr` and `getaddresses` parse mailbox addresses. These clients
lack Internet connections, filesystem Unix socket connections, TLS and SMTP login.

`ntpath` handles drive letters, UNC shares, reserved names and Windows path
normalization for strings and bytes. It uses the portable filesystem for file
queries. `glob.glob()` and `glob.iglob()` search this filesystem with `root_dir`,
recursive `**` patterns and optional hidden files. `glob.translate()` converts
a pathname pattern into a regular expression. Directory descriptors (`dir_fd`)
are unsupported.

Pass an explicit list of arguments to [`argparse`](https://ziran-lang.org/coverage/argparse).
[`Path` and `os.path`](https://ziran-lang.org/coverage/pathlib) share the in-memory
filesystem with `open()`. This example writes two characters. The file takes
three bytes because UTF-8 encodes `π` in two bytes.

```python
import argparse
import os.path
from pathlib import Path

parser = argparse.ArgumentParser(prog='notes')
parser.add_argument('--output', default='notes.txt')
args = parser.parse_args(['--output', 'log.txt'])
file = Path(args.output)
file.write_text('π\n')
print(file.name, os.path.getsize(file), file.read_text().strip())
```

```text
log.txt 3 π
```

`shlex.split` handles quoted words, escapes, comments and POSIX or non-POSIX
splitting. `shlex.quote` and `shlex.join` produce shell-quoted text. The
`shlex.shlex` class and source inclusion are unsupported.

`difflib.get_close_matches` ranks strings by similarity. `SequenceMatcher`
compares strings and sequences of string or numeric elements. It supports junk
predicates, automatic filtering of frequent elements, matching blocks, grouped
and ungrouped edit operations, all three ratios and changing either sequence.
Matches are triples with `a`, `b` and `size` fields. Their printed form is a
plain tuple. Custom equality, named tuple metadata and the text and HTML diff
formatters are unsupported.

`_string.formatter_parser` and `_string.formatter_field_name_split` return
iterators that parse one field or lookup at a time. Numeric keys use ZX numbers
and can lose precision above 2⁵³ − 1. `_json` provides `encode_basestring`,
`encode_basestring_ascii` and `scanstring`. `json.dumps` uses the same encoders.
`scanstring` counts Unicode characters for its cursor and `JSONDecodeError`
locations. The `_json` encoder and scanner factories are unsupported.

`json.JSONDecodeError(msg, doc, pos)` preserves `msg`, `doc`, `pos`, `lineno`,
`colno` and a single formatted message in `args`. Positions count Unicode
characters, so an emoji before the error counts as one character. The constructor
also accepts named arguments. Invalid `json.loads` input uses the shared C99
JSON scanner for its location.

```python
import json
error = json.JSONDecodeError("bad value", "😀\nx", 2)
print(error.lineno, error.colno)  # 2 1
print(error.msg, error.doc == "😀\nx", error.pos)  # bad value True 2
```

`io` and `_io` provide `StringIO` and `BytesIO` for in-memory reads, writes,
seeking, truncation and context management. Text streams count Unicode characters
and use the default newline mode. `_pyio` provides `BytesIO`. Its `StringIO`
wrapper uses a different position format and remains unsupported.

`open()`, `io.open`, `_io.open` and `_pyio.open` share the portable C99
filesystem. A path names a file in memory for the lifetime of the running image.
Files on the host are inaccessible. String paths support read, write, append,
exclusive creation and update modes. Binary reads return bytes. Text streams
use UTF-8 and universal newline conversion, count characters for reads and
writes, and use byte positions for seeking. Use `with` or `close()` to release
a stream. Only the default buffering and newline policies are supported.

Files returned by `open()` are their own iterators. Iterating reads lines
from the current position, so `next(stream)`, `readline()` and `seek()`
share a cursor for both binary and text files.

`linecache` retrieves source lines from the portable filesystem or a module
loader. `getlines()` retains the first read. Use `checkcache()` to discard
changed files or `updatecache()` to reload a particular file. Source encoding
comments use the encodings supported by `codecs`.

`tokenize.generate_tokens()` reads text a line at a time. `tokenize.tokenize()`
reads bytes and emits the detected encoding first. Both report Unicode column
positions, comments, indentation, operators and nested f-string fields. Pass
those records to `untokenize()` to reconstruct source, or use two-item pairs
when only token types and values matter. `_tokenize.TokenizerIter` exposes the
underlying tuples and can omit comments and non-significant newlines.

`tokenize.open()` reads source files using the supported `codecs` encodings
and recognizes a UTF-8 byte-order mark. `tabnanny.process_tokens()` detects
ambiguous indentation. `tabnanny.check()` checks files and directories. File
and syntax errors propagate to callers. The command-line interface and full
CPython syntax diagnostics remain outside this implementation.

`filecmp.cmp()` checks file type, size and modification time. Pass
`shallow=False` to compare contents even when the signatures match.
`filecmp.dircmp()` lists differences and visits subdirectories on demand.

`fileinput.FileInput` reads a sequence of explicit file paths. It tracks line
numbers across file boundaries, supports custom open hooks and reads gzip
streams through `hook_compressed`. Standard input and bzip2 streams remain
unsupported. With `inplace=True`, `print()` writes into the current file.
Use an explicit backup suffix such as `backup=".orig"` to keep the original
file, including if opening the replacement fails.

On command-line hosts, `input()` writes an optional prompt and reads a UTF-8
line from standard input. It raises `EOFError` when no more data is available.
Browser pages have no standard input. A comparison program can supply input
with a JSON string on its second line, as in the
[`input()` fixture](../tests/coverage/python/programs/builtin_input.py).

`codecs` and `_codecs` convert UTF-8, ASCII and Latin-1 data. `str.encode()`,
`bytes.decode()` and `bytearray.decode()` use the same codecs. The UTF-8 decoder
accepts incomplete trailing sequences when `final` is false. Strict and replacement
error handling are available. Ignoring errors during UTF-8 decoding is unsupported.
`encodings.normalize_encoding` normalizes ASCII names.

`contextvars` and `_contextvars` support `ContextVar` defaults, set and reset
tokens, context copies and `Context.run`. `queue` supports FIFO, LIFO, priority
and simple queues, including nonblocking operations, task accounting and shutdown.
`_queue` provides `SimpleQueue` and `Empty`. Operations that would have to wait for
another task raise `NotImplementedError`.

`pkgutil.iter_modules()` lists Python modules and packages in directories
and ZIP archives. `walk_packages()` recurses into linked packages and can
report import errors to a callback. `extend_path()` includes namespace
portions and `.pkg` records. Custom path hooks are unsupported.

`pkgutil.resolve_name()` accepts a dotted path or a `module:attribute` name.
It resolves modules linked into the image. Direct imports, `sys.modules`
and `importlib.import_module('sys')` share the same `sys` object. Discovering
a source or extension file does not load it into the image.

`site.makepath()` returns an absolute path and its normalized key. On POSIX,
`os.path.normcase()` preserves text and byte paths. `site.removeduppaths()`
updates `sys.path` in place and keeps the first occurrence of each path.
Linked applications do not run user startup scripts or process `.pth` files.

`quit()` and `exit()` close `sys.stdin` and raise `SystemExit` with the
supplied code. `copyright()` prints `sys.copyright`, `credits()` prints the
acknowledgments and `license()` pages through the bundled CPython license.
Press Return for another page or enter `q` to stop. `site.setquit()` and
`site.setcopyright()` restore these helpers after changes to `builtins`.
Interactive `help()` is unsupported.

## Names and identity

`import builtins` and `from builtins import name` expose the implemented constructors, functions and exception classes even if a local name shadows one of them. Scope-dependent calls such as `locals()` currently require a direct call by name.

At module scope, `globals()`, `locals()` and `vars()` share a mapping of initialized bindings. In functions, `locals()` and `vars()` take snapshots of arguments and local variables. `dir()` sorts the visible names. Only the zero-argument forms are supported. Dynamically adding names to a namespace does not create new compiler bindings.

`id()` assigns integer identities within a compiled module. Primitive values use the execution engine’s identity rules. `hash()` supports numeric values including complex numbers, tuples, frozen sets, custom `__hash__` methods and rejection of mutable containers. String and byte hashes are implementation-specific. Do not persist them or compare them across runtimes.

## Tk windows on Linux

Tkinter programs can create real Tk 8.6 windows from a saved ZX image or a native executable. Install the Tcl and Tk 8.6 shared libraries and provide an X display. The host opens the libraries when the first interpreter is created. Headless programs that do not use Tk need neither library. Browser, Android and Windows hosts do not provide this binding.

```python
import tkinter as tk
from tkinter import ttk

root = tk.Tk()
root.title('Counter')
value = tk.IntVar(root, value=0)

def advance():
    value.set(value.get() + 1)

ttk.Label(root, textvariable=value).pack()
ttk.Button(root, text='Advance', command=advance).pack()
root.mainloop()
```

Save the example as `counter.py`. Run `./ziran run counter.py` to use ZX.

For repeated launches, build once with `./ziran build counter.py -o build/counter.zx` and use `./ziran run build/counter.zx`. To measure packaged native code, run `./ziran package build/counter.zx -o build/counter-player` and launch `build/counter-player/ziran-run --config build/counter-player/launch.json`.

The Linux Python adapter compiles to ZX and calls the system Tcl/Tk 8.6 libraries. Widget calls pass Tcl object arguments, including lists and Unicode text. Python callbacks execute in ZX. Programs can also use `root.tk.call` and `root.tk.eval`.

The [Tkinter report](https://ziran-lang.org/coverage/tkinter) compares [the same Python program](../tests/coverage/tkinter/behavior.py) on CPython, the ZX interpreter and a native Linux executable. It exercises public exports of `tkinter`, `tkinter.ttk` and `tkinter.messagebox`, plus the public methods of 14 selected classes. Inherited methods run on each listed class. Dialog cases invoke real Tk buttons on a private display. The smaller cross-language examples exercise the portable C99 modules separately.

A passing case covers its inputs. Other Tk submodules, option combinations and platform behavior can differ. `readprofile` loads Tcl profiles and reports an error for dynamic Python profiles. `report_callback_exception` writes the exception name and message without a Python traceback.

## Compare Python core performance

Build the Linux compiler and runner, then compare the [six programs](../tests/benchmarks/python) with CPython in isolated mode, direct ZX execution, the opt-in ZX loop JIT and a packaged ZX ahead-of-time build.

```sh
python3 tests/benchmarks/python/run.py --jit --runs 9 --output /tmp/python-benchmarks.json
```

The [results](https://ziran-lang.org/coverage/python#python-benchmark) measure fresh processes from launch to exit. **ZX01 first** times `./ziran run file.py` with an empty compiler cache. **ZX01 repeat** runs the same command with the verified image cached. Both include launcher checks. The first run also includes compilation and linking. The **ZX01** and **ZX01 AOT** columns time prebuilt programs and exclude compilation and packaging.

On Linux x86-64 with SSE4.1, use `ZIRAN_ZX01_JIT=1 ./ziran run file.py` to enable native compilation of hot numeric loops. Use `ZIRAN_ZX01_JIT=profile` to see compiled loops, compilation time and native iteration counts on standard error. The **ZX01 JIT first** and **ZX01 JIT repeat** columns include the same launcher and cache checks as the direct source runs. In the prebuilt table, **ZX01 JIT** opens the same saved image as **ZX01**. Every JIT measurement includes compiling loops in the fresh process. A zero native iteration count means no iterations ran through the JIT. Omit `--jit` to run the other comparisons on a Linux host without JIT support.

Each round rotates launch order and compares every program’s output with CPython. Separate profiling runs record compiled and interpreted calls, allocations and garbage collection. The object benchmark updates a position through two methods and reads the new coordinates through a third. Compare each workload separately. The cost of creating a window and drawing widgets appears in the Tk results below.

## Compare Tk performance

Run the [benchmark](../tests/benchmarks/tk) on Linux with CPython 3.13, Cython, Python development headers, `cc`, Xvfb, xauth, xwininfo, ImageMagick and DejaVu Sans installed.

```sh
python3 tests/benchmarks/tk/run.py --output /tmp/tk-benchmarks.json
```

The harness runs the same source with CPython, an executable compiled by Cython with embedded CPython, the ZX interpreter reading a saved ZX image, and a native package built from that same image. It creates a private X display and verifies identical widget state and RGB pixels before timing. It rotates launch order over nine repetitions per runtime. The [results](https://ziran-lang.org/coverage/python#tk-benchmark) separate time to first window, 120 button callbacks with 2,400 rectangle updates, and complete process time. Compilation is excluded.

## Scope and limits

The [coverage report](https://ziran-lang.org/coverage/python) includes all 92 syntax alternatives in the pinned Python 3.13 abstract grammar, public builtins, standard library module names, Tkinter and ttk exports, and four selected packages. One passing [example](../tests/coverage/python/programs) demonstrates only the behavior exercised. The score gives equal weight to each entry, including individual constants and entire module names. Inspect the category breakdown for a more useful view of support.

- The import system resolves sibling modules, explicit Ziran package entries and selected library operations. A local CPython installation does not make arbitrary Python packages or extension modules available in ZX. Dynamic imports remain unsupported.
- Classes support bound methods, single inheritance, class decorators and zero-argument `super()` in derived methods. `abc.ABCMeta` supports abstract methods and virtual subclass registration. Multiple inheritance, user-defined metaclasses and the complete descriptor protocol remain unsupported.
- Numbers use ZX numbers and large integers use BigInt operations. Integer and floating-point type distinctions, identity, formatting and conversions can differ from CPython. Complex literals and basic arithmetic are available. Complex powers, some string conversions and exact floating-point output remain incomplete.
- List slice assignment supports resizing and extended slices. Class patterns use positional and named fields. Mapping patterns can capture remaining dictionary entries with `**rest`. General mapping protocols and exception chaining remain unsupported.

Run `npm run coverage:python` to reproduce the comparison. The [coverage workflow](../tests/coverage/README.md#python) lists its dependencies.
