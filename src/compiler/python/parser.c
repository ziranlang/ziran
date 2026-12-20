/* Use CPython's grammar at compile time only. The resulting module follows
 * the common dynamic binder, lowerer, image writer and execution path. */
#include "parser.h"
#include "../../platform/process.h"
#include "../../platform/streams.h"
#include "../../zx/guarded.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "intrinsics.h"
#include "tk.h"
#include "compat.h"
#include "selectors.h"

typedef struct Tree {
  const char *field, *kind, *text;
  size_t offset;
  struct Tree *child, *next;
} Tree;

typedef struct Binding {
  const char *name;
  int outer, parameter, global;
  struct Binding *next;
} Binding;

typedef struct ScopePy {
  Binding *bindings;
  const char *class_name;
  struct ScopePy *parent;
} ScopePy;

typedef struct FloatConstant {
  const char *text;
  double number;
  unsigned id;
  int negative;
  struct FloatConstant *next;
} FloatConstant;

typedef struct Python {
  struct Python *imports;
  Binding *libraries;
  FloatConstant *floats;
  Source *source, *generated;
  Arena *arena;
  ScopePy *scope;
  const char *compiler_root;
  unsigned serial, loop;
  const char *asyncio, *run_async;
  int async_entry, uses_tk, uses_namespace, uses_builtins;
  Tree *derived_method;
  int module_annotations, uses_annotations, uses_type_params, lazy_type;
  size_t capacity;
  char *buffer;
} Python;

/* Preorder records terminated by an empty line. Only identifiers and JSON
 * literals cross the line boundary. Validate scope errors without executing
 * imports, decorators, defaults or any other part of the user program.
 * Keep ordinary literals on CPython's built-in formatting path. Only strings
 * needing escapes use the string encoder. Infinite numbers still need JSON's
 * spelling instead of the shorter Python spelling. */
static const char grammar[] =
    "import _ast, sys\n"
    "emit = sys.stdout.write\n"
    "def record(field, node, literal=False):\n"
    "    if deferred and field in ('annotation', 'returns'):\n"
    "        import ast\n"
    "        node, literal = ast.unparse(node), True\n"
    "    kind = type(node).__name__\n"
    "    if isinstance(node, _ast.AST):\n"
    "        offset = lines[getattr(node, 'lineno', 1)-1] + getattr(node, "
    "'col_offset', 0)\n"
    "        emit(f'{field} {kind} {offset}\\n')\n"
    "        for key in node._fields:\n"
    "            value = getattr(node, key, None)\n"
    "            if isinstance(value, list):\n"
    "                for item in value:\n"
    "                    record(key, item)\n"
    "            elif key == 'value' and kind in ('Constant', 'MatchSingleton'):\n"
    "                record(key, value, True)\n"
    "            elif value is not None:\n"
    "                record(key, value)\n"
    "    else:\n"
    "        if isinstance(node, bytes): node = list(node)\n"
    "        if isinstance(node, complex): node = [node.real, node.imag]\n"
    "        if literal and kind != 'ellipsis':\n"
    "            if node is None:\n"
    "                node = 'null'\n"
    "            elif type(node) is bool:\n"
    "                node = 'true' if node else 'false'\n"
    "            elif (type(node) is str and node.isascii() and node.isprintable()\n"
    "                  and '\"' not in node and '\\\\' not in node):\n"
    "                node = '\"' + node + '\"'\n"
    "            elif type(node) is str:\n"
    "                from _json import encode_basestring_ascii\n"
    /* Quote explicit high surrogates before JSON expands supplementary scalars.
     * U+FFFF outside this two-unit token is always literal. */
    "                if not node.isascii():\n"
    "                    node = ''.join(c + chr(0xffff) if 0xd800 <= ord(c) <= 0xdbff "
    "else c for c in node)\n"
    "                node = encode_basestring_ascii(node)\n"
    "            elif type(node) is float and -1e999 < node < 1e999:\n"
    "                node = repr(node)\n"
    "            elif kind == 'bytes':\n"
    "                node = str(node)\n"
    "            elif kind == 'complex' and all(-1e999 < n < 1e999 for n in node):\n"
    "                node = str(node)\n"
    "            elif type(node) is not int:\n"
    "                import json\n"
    "                node = json.dumps(node)\n"
    "        emit(f'{field} {kind} 0 {node}\\n')\n"
    "    emit('\\n')\n"
    "def parse(data, path):\n"
    "    global lines, deferred\n"
    "    tree = compile(data, path, 'exec', flags=_ast.PyCF_ONLY_AST)\n"
    /* Use the validated code flags for this source. Unparse syntax only,
     * without resolving or evaluating any of its annotation expressions. */
    "    deferred = compile(tree, path, 'exec').co_flags & 0x1000000\n"
    "    lines = [0]\n"
    "    for line in data.splitlines(True):\n"
    "        lines.append(lines[-1] + len(line))\n"
    "    record('root', tree)\n"
    /* Isolated CPython loads warnings on its first diagnostic. In that case
       leave this tree uncached. Once loaded, reset the warning registry per
       source so repeated warnings still reach stderr and bypass the cache. */
    "def request(data, path):\n"
    "    if 'warnings' not in sys.modules:\n"
    "        parse(data, path)\n"
    "        if 'warnings' in sys.modules: print('warning')\n"
    "        return\n"
    "    import warnings\n"
    "    with warnings.catch_warnings():\n"
    "        warned = False\n"
    "        show = warnings.showwarning\n"
    "        def warning(*args, **kwargs):\n"
    "            nonlocal warned\n"
    "            warned = True\n"
    "            show(*args, **kwargs)\n"
    "        warnings.showwarning = warning\n"
    "        parse(data, path)\n"
    "        if warned: print('warning')\n"
#ifdef __linux__
    "stream = sys.stdin.buffer\n"
    "for header in stream:\n"
    "    size, length = map(int, header.split())\n"
    "    path = stream.read(size).decode(sys.getfilesystemencoding(),\n"
    "                                    'surrogateescape')\n"
    "    data = stream.read(length)\n"
    "    if len(data) != length: raise EOFError('incomplete Python source')\n"
    "    request(data, path)\n"
    "    del data\n"
    "    emit('\\0')\n"
    "    sys.stdout.flush()\n"
#else
    "request(sys.stdin.buffer.read(), sys.argv[1])\n"
#endif
    ;

#include "syntax_cache.h"

#ifdef __linux__
typedef struct ParsedSource {
  PythonCacheEntry cache;
  char *bytes;
  size_t length;
  struct ParsedSource *next;
} ParsedSource;

typedef struct PythonParser {
  ZiranChannel channel;
  ParsedSource *pending;
  int failed, close_error;
} PythonParser;

void python_parser_finish(Arena *arena) {
  PythonParser *parser = arena->python_parser;
  if (parser) {
    parser->close_error = ziran_channel_finish(&parser->channel) != 0;
  }
}

/* Do not publish a partial cache when the parser sends a final response
   but fails before exiting. Each source has a separate warning marker. */
void python_parser_wait(Arena *arena) {
  PythonParser *parser = arena->python_parser;
  if (!parser) {
    return;
  }
  int failed =
      ziran_channel_wait(&parser->channel) || parser->failed || parser->close_error;
  arena->python_parser = NULL;
  for (ParsedSource *item = parser->pending; item; item = item->next) {
    if (!failed) {
      python_cache_write(arena, &item->cache, item->bytes, item->length);
    }
    free(item->bytes);
  }
  if (failed && !parser->failed) {
    zx_error("Python parser failed during shutdown");
  }
}
#endif

static Tree *decode(Python *p, char **input, unsigned depth) {
  if (depth > 600) {
    source_error(p->source, 0, "Python tree too deep");
  }
  Tree *node = source_alloc(p->arena, sizeof *node);
  char *line = *input, *end = strchr(line, '\n');
  if (!end) {
    source_error(p->source, 0, "incomplete Python syntax tree");
  }
  *end = 0;
  *input = end + 1;
  char *kind = strchr(line, ' '), *offset = kind ? strchr(kind + 1, ' ') : NULL;
  if (!offset) {
    source_error(p->source, 0, "invalid Python syntax tree");
  }
  *kind++ = 0;
  *offset++ = 0;
  node->field = line;
  node->kind = kind;
  node->offset = strtoul(offset, &end, 10);
  node->text = *end == ' ' ? end + 1 : "";
  Tree **tail = &node->child;
  while (**input != '\n') {
    *tail = decode(p, input, depth + 1);
    tail = &(*tail)->next;
  }
  (*input)++;
  return node;
}

static Tree *parse_tree(Python *p) {
  Source *s = p->source;
  PythonCacheEntry cache = {0};
  char *input = python_syntax_read(s, &cache);
  if (input) {
    return decode(p, &input, 0);
  }
  ZiranProcessResult result = {0};
#ifdef __linux__
  /* Request only the exact sources reached by the linker. The two byte
     counts cover paths containing newlines, overlays and encoded sources.
     Names and escaped literals in a reply cannot contain a raw NUL. */
  PythonParser *session = p->arena->python_parser;
  if (!session) {
    const char *argv[] = {"python3", "-I", "-S", "-c", grammar, NULL};
    session = source_alloc(p->arena, sizeof *session);
    if (ziran_channel_open(&session->channel, argv)) {
      source_error(s, 0, "Python frontend requires python3 on PATH");
    }
    p->arena->python_parser = session;
  }
  ZiranChannel *parser = &session->channel;
  char header[64];
  size_t path_size = strlen(s->path);
  int n = snprintf(header, sizeof header, "%zu %zu\n", path_size, s->length);
  if (n < 0 || (size_t)n >= sizeof header || ziran_channel_send(parser, header, n) ||
      ziran_channel_send(parser, s->path, path_size) ||
      ziran_channel_send(parser, s->text, s->length) ||
      ziran_channel_receive(parser, &result.output, &result.length)) {
    session->failed = 1;
    python_parser_finish(p->arena);
    python_parser_wait(p->arena);
    source_error(s, 0, "Python parser rejected source");
  }
#else
  FILE *file = host_stream_input(s->text, s->length);
  if (!file) {
    source_error(s, 0, "cannot prepare Python input");
  }
  const char *argv[] = {"python3", "-I", "-S", "-c", grammar, s->path, NULL};
  ZiranProcess process = {.argv = argv, .input = file, .capture_output = 1};
  int failed = ziran_process_run(&process, &result);
  fclose(file);
  if (failed) {
    source_error(s, 0, "Python frontend requires python3 on PATH");
  }
  if (result.status) {
    free(result.output);
    source_error(s, 0, "Python parser rejected source");
  }
#endif
  input = source_text(p->arena, result.output, result.length);
  Tree *tree = decode(p, &input, 0);
  /* Never suppress diagnostics on the next build. */
  if (!*input && cache.path) {
#ifdef __linux__
    ParsedSource *item = source_alloc(p->arena, sizeof *item);
    *item = (ParsedSource){cache, result.output, result.length, session->pending};
    session->pending = item;
    return tree;
#else
    python_cache_write(p->arena, &cache, result.output, result.length);
#endif
  }
  free(result.output);
  return tree;
}

static int is(Tree *n, const char *kind) {
  return n && !strcmp(n->kind, kind);
}

static Tree *find(Tree *n, const char *name) {
  for (; n; n = n->next) {
    if (!strcmp(n->field, name)) {
      return n;
    }
  }
  return NULL;
}

static Tree *field(Tree *n, const char *name) {
  return n ? find(n->child, name) : NULL;
}

static Tree *more(Tree *n) {
  return n ? find(n->next, n->field) : NULL;
}

static const char *text(Tree *n, const char *key) {
  Tree *value = field(n, key);
  return value ? value->text : "";
}

static int count(Tree *n) {
  int length = 0;
  for (; n; n = more(n)) {
    length++;
  }
  return length;
}

static _Noreturn void unsupported(Python *p, Tree *n, const char *what) {
  source_error(p->source, n->offset, "Python: unsupported %s (%s)", what, n->kind);
}

static void emit(Python *p, const char *fmt, ...) {
  va_list args, copy;
  va_start(args, fmt);
  va_copy(copy, args);
  int size = vsnprintf(NULL, 0, fmt, copy);
  va_end(copy);
  size_t used = p->generated->length;
  if (size < 0 || used + size >= SIZE_MAX / 2) {
    source_error(p->source, 0, "Python module too large");
  }
  if (used + size + 1 > p->capacity) {
    p->capacity = 2 * (used + size + 1024);
    char *buffer = source_alloc(p->arena, p->capacity);
    if (used) {
      memcpy(buffer, p->buffer, used);
    }
    p->buffer = buffer;
  }
  vsnprintf(p->buffer + used, size + 1, fmt, args);
  va_end(args);
  p->generated->length += size;
}

static void mark(Python *p, Tree *n) {
  SourcePosition *pos = source_alloc(p->arena, sizeof *pos);
  *pos = (SourcePosition){p->arena->positions, p->generated, p->source,
                          p->generated->length, n->offset};
  p->arena->positions = pos;
}

static Binding *lookup(ScopePy *scope, const char *name) {
  for (Binding *b = scope->bindings; b; b = b->next) {
    if (!strcmp(name, b->name)) {
      return b;
    }
  }
  return NULL;
}

static void bind_name(Python *p, const char *name, int outer) {
  if (!*name) {
    return;
  }
  Binding *b = lookup(p->scope, name);
  if (!b) {
    b = source_alloc(p->arena, sizeof *b);
    *b = (Binding){.name = name, .next = p->scope->bindings};
    p->scope->bindings = b;
  }
  b->outer |= outer;
}

static int function(Tree *n) {
  return is(n, "FunctionDef") || is(n, "AsyncFunctionDef") || is(n, "Lambda");
}

static int comprehension(Tree *n) {
  return field(n, "generators") != NULL;
}

static const char *tk_module(const char *module) {
  static const char *const names[] = {"tkinter",
                                      "tkinter.ttk",
                                      "tkinter.constants",
                                      "tkinter.messagebox",
                                      "tkinter.filedialog",
                                      "tkinter.font",
                                      NULL};
  for (size_t i = 0; names[i]; ++i) {
    if (!strcmp(names[i], module)) {
      return names[i] + strlen("tkinter");
    }
  }
  return NULL;
}

static const char *const *tk_names(const char *suffix) {
  if (!*suffix) {
    return tk_exports;
  }
  if (!strcmp(suffix, ".ttk")) {
    return ttk_exports;
  }
  if (!strcmp(suffix, ".constants")) {
    return tk_constants;
  }
  return NULL;
}

static const char *const errno_names[] = {"errorcode",
#define PY_ERROR_CODE(name) #name,
#include "error_codes.h"
#undef PY_ERROR_CODE
                                          NULL};

static const int errno_values[] = {
#define PY_ERROR_CODE(name) name,
#include "error_codes.h"
#undef PY_ERROR_CODE
};

/* Use the same ordered __all__ for lexical bindings, import execution and
 * module introspection. A module may also expose names outside __all__. */
static const char *const *library_exports(const char *module) {
  static const char *const mimetypes_names[] = {
      "knownfiles",      "inited",          "MimeTypes",
      "guess_type",      "guess_file_type", "guess_all_extensions",
      "guess_extension", "add_type",        "init",
      "read_mime_types", "suffix_map",      "encodings_map",
      "types_map",       "common_types",    NULL};
  static const char *const abc_core_names[] = {"get_cache_token", NULL};
  static const char *const abc_names[] = {"abstractmethod",
                                          "abstractclassmethod",
                                          "abstractstaticmethod",
                                          "abstractproperty",
                                          "get_cache_token",
                                          "ABCMeta",
                                          "update_abstractmethods",
                                          "ABC",
                                          NULL};
  static const char *const cmath_names[] = {
      "acos", "acosh", "asin", "asinh", "atan",    "atanh",    "cos",   "cosh",
      "e",    "exp",   "inf",  "infj",  "isclose", "isfinite", "isinf", "isnan",
      "log",  "log10", "nan",  "nanj",  "phase",   "pi",       "polar", "rect",
      "sin",  "sinh",  "sqrt", "tan",   "tanh",    "tau",      NULL};
  static const char *const enum_names[] = {"Enum",   "EnumType", "EnumMeta",  "auto",
                                           "unique", "member",   "nonmember", NULL};
  static const char *const pprint_names[] = {"pprint",      "pformat",  "isreadable",
                                             "isrecursive", "saferepr", "PrettyPrinter",
                                             "pp",          NULL};
  static const char *const ipaddress_names[] = {"ip_address",
                                                "ip_network",
                                                "ip_interface",
                                                "IPv4Address",
                                                "IPv6Address",
                                                "IPv4Interface",
                                                "IPv6Interface",
                                                "IPv4Network",
                                                "IPv6Network",
                                                "AddressValueError",
                                                "NetmaskValueError",
                                                "v4_int_to_packed",
                                                "v6_int_to_packed",
                                                "summarize_address_range",
                                                "collapse_addresses",
                                                "get_mixed_type_key",
                                                "IPV4LENGTH",
                                                "IPV6LENGTH",
                                                NULL};
  static const char *const configparser_names[] = {"NoSectionError",
                                                   "DuplicateOptionError",
                                                   "DuplicateSectionError",
                                                   "NoOptionError",
                                                   "InterpolationError",
                                                   "InterpolationDepthError",
                                                   "InterpolationMissingOptionError",
                                                   "InterpolationSyntaxError",
                                                   "ParsingError",
                                                   "MissingSectionHeaderError",
                                                   "MultilineContinuationError",
                                                   "ConfigParser",
                                                   "RawConfigParser",
                                                   "Interpolation",
                                                   "BasicInterpolation",
                                                   "ExtendedInterpolation",
                                                   "SectionProxy",
                                                   "ConverterMapping",
                                                   "DEFAULTSECT",
                                                   "MAX_INTERPOLATION_DEPTH",
                                                   "UNNAMED_SECTION",
                                                   NULL};
  static const char *const tomllib_names[] = {"loads", "load", "TOMLDecodeError", NULL};
  static const char *const ntpath_names[] = {"normcase",
                                             "isabs",
                                             "join",
                                             "splitdrive",
                                             "splitroot",
                                             "split",
                                             "splitext",
                                             "basename",
                                             "dirname",
                                             "commonprefix",
                                             "getsize",
                                             "getmtime",
                                             "getatime",
                                             "getctime",
                                             "islink",
                                             "exists",
                                             "lexists",
                                             "isdir",
                                             "isfile",
                                             "ismount",
                                             "isreserved",
                                             "expanduser",
                                             "expandvars",
                                             "normpath",
                                             "abspath",
                                             "curdir",
                                             "pardir",
                                             "sep",
                                             "pathsep",
                                             "defpath",
                                             "altsep",
                                             "extsep",
                                             "devnull",
                                             "realpath",
                                             "supports_unicode_filenames",
                                             "relpath",
                                             "samefile",
                                             "sameopenfile",
                                             "samestat",
                                             "commonpath",
                                             "isjunction",
                                             "isdevdrive",
                                             "ALLOW_MISSING",
                                             NULL};
  static const char *const glob_names[] = {"glob", "iglob", "escape", "translate",
                                           NULL};
  static const char *const filecmp_names[] = {
      "clear_cache", "cmp", "dircmp", "cmpfiles", "DEFAULT_IGNORES", NULL};
  static const char *const fileinput_names[] = {
      "input",           "close",        "nextfile",    "filename", "lineno",
      "filelineno",      "fileno",       "isfirstline", "isstdin",  "FileInput",
      "hook_compressed", "hook_encoded", NULL};
  static const char *const linecache_names[] = {"getline", "clearcache", "checkcache",
                                                "lazycache", NULL};
  static const char *const py_abc_names[] = {"ABCMeta", "get_cache_token", NULL};
  static const char *const statistics_helper_names[] = {NULL};
  static const char *const collection_names[] = {
      "ChainMap",   "Counter",     "OrderedDict", "UserDict",   "UserList",
      "UserString", "defaultdict", "deque",       "namedtuple", NULL};
  static const char *const collection_protocols[] = {
      "Awaitable",  "Coroutine",  "AsyncIterable",  "AsyncIterator",   "AsyncGenerator",
      "Hashable",   "Iterable",   "Iterator",       "Generator",       "Reversible",
      "Sized",      "Container",  "Callable",       "Collection",      "Set",
      "MutableSet", "Mapping",    "MutableMapping", "MappingView",     "KeysView",
      "ItemsView",  "ValuesView", "Sequence",       "MutableSequence", "ByteString",
      "Buffer",     NULL};
  static const char *const time_names[] = {"asctime",  "ctime",    "gmtime",
                                           "strftime", "strptime", "struct_time",
                                           "time",     "time_ns",  NULL};
  static const char *const strptime_names[] = {NULL};
  static const char *const core_typing_names[] = {
      "Generic",       "NoDefault",       "ParamSpec",
      "ParamSpecArgs", "ParamSpecKwargs", "TypeAliasType",
      "TypeVar",       "TypeVarTuple",    NULL};
  static const char *const typing_names[] = {"Generic",
                                             "ParamSpec",
                                             "ParamSpecArgs",
                                             "ParamSpecKwargs",
                                             "TypeAliasType",
                                             "TypeVarTuple",
                                             "Any",
                                             "Never",
                                             "NoReturn",
                                             "Self",
                                             "LiteralString",
                                             "TypeAlias",
                                             "NoDefault",
                                             "ClassVar",
                                             "Final",
                                             "Required",
                                             "NotRequired",
                                             "ReadOnly",
                                             "TypeGuard",
                                             "TypeIs",
                                             "Unpack",
                                             "List",
                                             "Dict",
                                             "Tuple",
                                             "Set",
                                             "FrozenSet",
                                             "Type",
                                             "Union",
                                             "Optional",
                                             "Literal",
                                             "Annotated",
                                             "get_origin",
                                             "get_args",
                                             "get_type_hints",
                                             "NewType",
                                             "TypeVar",
                                             "TYPE_CHECKING",
                                             "cast",
                                             "assert_type",
                                             "final",
                                             "override",
                                             "no_type_check",
                                             NULL};
  static const char *const types_names[] = {
      "SimpleNamespace", "MappingProxyType", "GenericAlias",       "UnionType",
      "NoneType",        "EllipsisType",     "NotImplementedType", NULL};
  static const char *const dataclasses_names[] = {
      "dataclass",    "field",   "Field",          "FrozenInstanceError",
      "InitVar",      "KW_ONLY", "MISSING",        "fields",
      "asdict",       "astuple", "make_dataclass", "replace",
      "is_dataclass", NULL};
  static const char *const array_names[] = {"array", "ArrayType", "typecodes", NULL};
  static const char *const decimal_names[] = {"Decimal",
                                              "Context",
                                              "DecimalTuple",
                                              "getcontext",
                                              "setcontext",
                                              "localcontext",
                                              "DecimalException",
                                              "InvalidOperation",
                                              "DivisionByZero",
                                              "Inexact",
                                              "Rounded",
                                              "Subnormal",
                                              "Overflow",
                                              "Underflow",
                                              "Clamped",
                                              "FloatOperation",
                                              "ROUND_CEILING",
                                              "ROUND_FLOOR",
                                              "ROUND_DOWN",
                                              "ROUND_UP",
                                              "ROUND_HALF_UP",
                                              "ROUND_HALF_DOWN",
                                              "ROUND_HALF_EVEN",
                                              "ROUND_05UP",
                                              NULL};
  static const char *const pickle_names[] = {
      "PickleError", "PicklingError", "UnpicklingError", "Pickler", "Unpickler", "dump",
      "dumps",       "load",          "loads",           NULL};
  static const char *const pickle_published[] = {"PickleError",
                                                 "PicklingError",
                                                 "UnpicklingError",
                                                 "Pickler",
                                                 "Unpickler",
                                                 "dump",
                                                 "dumps",
                                                 "load",
                                                 "loads",
                                                 "HIGHEST_PROTOCOL",
                                                 "DEFAULT_PROTOCOL",
                                                 NULL};
  static const char *const pickletools_names[] = {"genops", NULL};
  static const char *const fractions_names[] = {"Fraction", NULL};
  static const char *const numbers_names[] = {"Number",   "Complex",  "Real",
                                              "Rational", "Integral", NULL};
  static const char *const colorsys_names[] = {"rgb_to_yiq", "yiq_to_rgb", "rgb_to_hls",
                                               "hls_to_rgb", "rgb_to_hsv", "hsv_to_rgb",
                                               NULL};
  static const char *const fnmatch_names[] = {"filter", "fnmatch", "fnmatchcase",
                                              "translate", NULL};
  static const char *const keyword_names[] = {"iskeyword", "issoftkeyword", "kwlist",
                                              "softkwlist", NULL};
  static const char *const textwrap_names[] = {
      "TextWrapper", "wrap", "fill", "dedent", "indent", "shorten", NULL};
  /* CPython 3.13 token numbers follow the public names in order from
   * ENDMARKER through N_TOKENS. NT_OFFSET begins the parser range. */
  /* tokenize re-exports the same ordered vocabulary before its own API. */
#define PY_TOKEN_EXPORTS                                                               \
  "tok_name", "ISTERMINAL", "ISNONTERMINAL", "ISEOF", "EXACT_TOKEN_TYPES",             \
      "ENDMARKER", "NAME", "NUMBER", "STRING", "NEWLINE", "INDENT", "DEDENT", "LPAR",  \
      "RPAR", "LSQB", "RSQB", "COLON", "COMMA", "SEMI", "PLUS", "MINUS", "STAR",       \
      "SLASH", "VBAR", "AMPER", "LESS", "GREATER", "EQUAL", "DOT", "PERCENT",          \
      "LBRACE", "RBRACE", "EQEQUAL", "NOTEQUAL", "LESSEQUAL", "GREATEREQUAL", "TILDE", \
      "CIRCUMFLEX", "LEFTSHIFT", "RIGHTSHIFT", "DOUBLESTAR", "PLUSEQUAL", "MINEQUAL",  \
      "STAREQUAL", "SLASHEQUAL", "PERCENTEQUAL", "AMPEREQUAL", "VBAREQUAL",            \
      "CIRCUMFLEXEQUAL", "LEFTSHIFTEQUAL", "RIGHTSHIFTEQUAL", "DOUBLESTAREQUAL",       \
      "DOUBLESLASH", "DOUBLESLASHEQUAL", "AT", "ATEQUAL", "RARROW", "ELLIPSIS",        \
      "COLONEQUAL", "EXCLAMATION", "OP", "TYPE_IGNORE", "TYPE_COMMENT",                \
      "SOFT_KEYWORD", "FSTRING_START", "FSTRING_MIDDLE", "FSTRING_END", "COMMENT",     \
      "NL", "ERRORTOKEN", "ENCODING", "N_TOKENS", "NT_OFFSET"
  static const char *const token_names[] = {PY_TOKEN_EXPORTS, NULL};
  static const char *const tokenize_names[] = {PY_TOKEN_EXPORTS,
                                               "tokenize",
                                               "generate_tokens",
                                               "detect_encoding",
                                               "untokenize",
                                               "TokenInfo",
                                               "open",
                                               "TokenError",
                                               NULL};
#undef PY_TOKEN_EXPORTS
  static const char *const hashlib_names[] = {"md5",
                                              "sha1",
                                              "sha224",
                                              "sha256",
                                              "sha384",
                                              "sha512",
                                              "new",
                                              "algorithms_guaranteed",
                                              "algorithms_available",
                                              "file_digest",
                                              NULL};
  static const char *const sys_names[] = {"exception", "exit", NULL};
  static const char *const sha3_names[] = {
      "sha3_224", "sha3_256", "sha3_384", "sha3_512", "shake_128", "shake_256", NULL};
  static const char *const blake2_names[] = {"blake2b",
                                             "blake2s",
                                             "BLAKE2B_SALT_SIZE",
                                             "BLAKE2B_PERSON_SIZE",
                                             "BLAKE2B_MAX_KEY_SIZE",
                                             "BLAKE2B_MAX_DIGEST_SIZE",
                                             "BLAKE2S_SALT_SIZE",
                                             "BLAKE2S_PERSON_SIZE",
                                             "BLAKE2S_MAX_KEY_SIZE",
                                             "BLAKE2S_MAX_DIGEST_SIZE",
                                             NULL};
  static const char *const secrets_names[] = {
      "choice",        "randbelow",      "randbits",
      "SystemRandom",  "token_bytes",    "token_hex",
      "token_urlsafe", "compare_digest", NULL};
  static const char *const hmac_names[] = {
      "trans_5C", "trans_36", "digest_size",    "new",
      "digest",   "HMAC",     "compare_digest", NULL};
  static const char *const hashlib_low_names[] = {"new",
                                                  "HASH",
                                                  "HMAC",
                                                  "UnsupportedDigestmodError",
                                                  "openssl_md5",
                                                  "openssl_sha1",
                                                  "openssl_sha224",
                                                  "openssl_sha256",
                                                  "openssl_sha384",
                                                  "openssl_sha512",
                                                  "hmac_new",
                                                  "hmac_digest",
                                                  "compare_digest",
                                                  NULL};
  static const char *const md5_low_names[] = {"md5", "MD5Type", NULL};
  static const char *const sha1_low_names[] = {"sha1", "SHA1Type", NULL};
  static const char *const sha2_low_names[] = {"sha224",     "sha256",     "sha384",
                                               "sha512",     "SHA224Type", "SHA256Type",
                                               "SHA384Type", "SHA512Type", NULL};
  static const char *const uuid_names[] = {"UUID",
                                           "SafeUUID",
                                           "RESERVED_NCS",
                                           "RFC_4122",
                                           "RESERVED_MICROSOFT",
                                           "RESERVED_FUTURE",
                                           "uuid3",
                                           "uuid4",
                                           "uuid5",
                                           "NAMESPACE_DNS",
                                           "NAMESPACE_URL",
                                           "NAMESPACE_OID",
                                           "NAMESPACE_X500",
                                           NULL};
  static const char *const wave_names[] = {"open", "Error", "Wave_read", "Wave_write",
                                           NULL};
  static const char *const zipfile_names[] = {
      "BadZipFile",   "BadZipfile", "error",      "ZIP_STORED", "ZIP_DEFLATED",
      "ZIP_BZIP2",    "ZIP_LZMA",   "is_zipfile", "ZipInfo",    "ZipFile",
      "LargeZipFile", "Path",       NULL};
  static const char *const zipapp_names[] = {"ZipAppError", "create_archive",
                                             "get_interpreter", NULL};
  static const char *const tarfile_names[] = {
      "TarFile",     "TarInfo",          "is_tarfile",   "TarError",
      "ReadError",   "CompressionError", "StreamError",  "ExtractError",
      "HeaderError", "ENCODING",         "USTAR_FORMAT", "GNU_FORMAT",
      "PAX_FORMAT",  "DEFAULT_FORMAT",   "open",         NULL};
  static const char *const shutil_names[] = {
      "copyfileobj", "copyfile",        "copymode", "copy",          "copytree", "move",
      "rmtree",      "ignore_patterns", "Error",    "SameFileError", NULL};
  static const char *const plist_names[] = {"InvalidFileException",
                                            "FMT_XML",
                                            "FMT_BINARY",
                                            "load",
                                            "dump",
                                            "loads",
                                            "dumps",
                                            "UID",
                                            NULL};
  static const char *const gettext_names[] = {"GNUTranslations", "NullTranslations",
                                              NULL};
  static const char *const wsgi_names[] = {"util", "headers", NULL};
  static const char *const wsgi_util_names[] = {
      "FileWrapper",     "guess_scheme",           "application_uri", "request_uri",
      "shift_path_info", "setup_testing_defaults", "is_hop_by_hop",   NULL};
  static const char *const wsgi_header_names[] = {"Headers", NULL};
  static const char *const sched_names[] = {"scheduler", NULL};
  static const char *const rpc_names[] = {"client", NULL};
  static const char *const rpc_client_names[] = {
      "Error",        "Fault",       "ResponseError", "Binary",    "DateTime",
      "Boolean",      "boolean",     "MININT",        "MAXINT",    "Marshaller",
      "Unmarshaller", "ExpatParser", "escape",        "getparser", "dumps",
      "loads",        NULL};
  static const char *const dbm_names[] = {"open", "whichdb", "error", NULL};
  static const char *const dumb_names[] = {"error", "open", NULL};
  static const char *const shelf_names[] = {"Shelf", "DbfilenameShelf", "open", NULL};
  static const char *const expat_names[] = {"ParserCreate", "ExpatError", "error",
                                            "ErrorString", NULL};
  static const char *const accelerator_names[] = {
      "Element", "SubElement", "TreeBuilder", "XMLParser", "ParseError", NULL};
  static const char *const xml_names[] = {"etree", "parsers", NULL};
  static const char *const etree_names[] = {"ElementTree", NULL};
  static const char *const parser_names[] = {"expat", NULL};
  static const char *const tree_names[] = {"Comment",
                                           "Element",
                                           "ElementTree",
                                           "fromstring",
                                           "fromstringlist",
                                           "indent",
                                           "iselement",
                                           "iterparse",
                                           "parse",
                                           "ParseError",
                                           "PI",
                                           "ProcessingInstruction",
                                           "QName",
                                           "SubElement",
                                           "tostring",
                                           "TreeBuilder",
                                           "VERSION",
                                           "XML",
                                           "XMLID",
                                           "XMLParser",
                                           "XMLPullParser",
                                           "register_namespace",
                                           NULL};
  static const char *const tokenizer_names[] = {"TokenizerIter", NULL};
  static const char *const tabnanny_names[] = {"check", "NannyNag", "process_tokens",
                                               NULL};
  static const char *const nturl2path_names[] = {"url2pathname", "pathname2url", NULL};
  static const char *const quopri_names[] = {"encode", "decode", "encodestring",
                                             "decodestring", NULL};
  static const char *const reprlib_names[] = {"Repr", "repr", "recursive_repr", NULL};
  static const char *const getopt_names[] = {"GetoptError", "error", "getopt",
                                             "gnu_getopt", NULL};
  static const char *const graphlib_names[] = {"TopologicalSorter", "CycleError", NULL};
  static const char *const copy_names[] = {"Error", "copy", "deepcopy", "replace",
                                           NULL};
  static const char *const copyreg_names[] = {
      "pickle",           "constructor",           "add_extension",
      "remove_extension", "clear_extension_cache", NULL};
  static const char *const compat_pickle_names[] = {"IMPORT_MAPPING",
                                                    "REVERSE_IMPORT_MAPPING",
                                                    "NAME_MAPPING",
                                                    "REVERSE_NAME_MAPPING",
                                                    "PYTHON2_EXCEPTIONS",
                                                    "MULTIPROCESSING_EXCEPTIONS",
                                                    "PYTHON3_OSERROR_EXCEPTIONS",
                                                    "PYTHON3_IMPORTERROR_EXCEPTIONS",
                                                    NULL};
  static const char *const opcode_metadata_names[] = {
      "_specializations", "_specialized_opmap",      "opmap",
      "HAVE_ARGUMENT",    "MIN_INSTRUMENTED_OPCODE", NULL};
  static const char *const opcode_core_names[] = {"stack_effect",
                                                  "is_valid",
                                                  "has_arg",
                                                  "has_const",
                                                  "has_name",
                                                  "has_jump",
                                                  "has_free",
                                                  "has_local",
                                                  "has_exc",
                                                  "get_nb_ops",
                                                  "get_intrinsic1_descs",
                                                  "get_intrinsic2_descs",
                                                  "get_specialization_stats",
                                                  NULL};
  if (!strcmp(module, "_compat_pickle")) {
    return compat_pickle_names;
  }
  if (!strcmp(module, "_opcode_metadata")) {
    return opcode_metadata_names;
  }
  if (!strcmp(module, "_opcode")) {
    return opcode_core_names;
  }
  if (!strcmp(module, "abc")) {
    return abc_names;
  }
  if (!strcmp(module, "_abc")) {
    return abc_core_names;
  }
  if (!strcmp(module, "enum")) {
    return enum_names;
  }
  if (!strcmp(module, "pprint")) {
    return pprint_names;
  }
  if (!strcmp(module, "ipaddress")) {
    return ipaddress_names;
  }
  if (!strcmp(module, "configparser")) {
    return configparser_names;
  }
  if (!strcmp(module, "tomllib")) {
    return tomllib_names;
  }
  if (!strcmp(module, "ntpath")) {
    return ntpath_names;
  }
  if (!strcmp(module, "glob")) {
    return glob_names;
  }
  if (!strcmp(module, "filecmp")) {
    return filecmp_names;
  }
  if (!strcmp(module, "fileinput")) {
    return fileinput_names;
  }
  if (!strcmp(module, "linecache")) {
    return linecache_names;
  }
  if (!strcmp(module, "_py_abc")) {
    return py_abc_names;
  }
  if (!strcmp(module, "_statistics")) {
    return statistics_helper_names;
  }
  if (!strcmp(module, "collections")) {
    return collection_names;
  }
  if (!strcmp(module, "_collections_abc") || !strcmp(module, "collections.abc")) {
    return collection_protocols;
  }
  if (!strcmp(module, "time")) {
    return time_names;
  }
  if (!strcmp(module, "_strptime")) {
    return strptime_names;
  }
  if (!strcmp(module, "_typing")) {
    return core_typing_names;
  }
  if (!strcmp(module, "typing")) {
    return typing_names;
  }
  if (!strcmp(module, "types")) {
    return types_names;
  }
  if (!strcmp(module, "dataclasses")) {
    return dataclasses_names;
  }
  if (!strcmp(module, "array")) {
    return array_names;
  }
  if (!strcmp(module, "cmath")) {
    return cmath_names;
  }
  if (!strcmp(module, "decimal") || !strcmp(module, "_decimal") ||
      !strcmp(module, "_pydecimal")) {
    return decimal_names;
  }
  if (!strcmp(module, "pickle")) {
    return pickle_published;
  }
  if (!strcmp(module, "_pickle")) {
    return pickle_names;
  }
  if (!strcmp(module, "pickletools")) {
    return pickletools_names;
  }
  if (!strcmp(module, "fractions")) {
    return fractions_names;
  }
  if (!strcmp(module, "numbers")) {
    return numbers_names;
  }
  if (!strcmp(module, "colorsys")) {
    return colorsys_names;
  }
  if (!strcmp(module, "fnmatch")) {
    return fnmatch_names;
  }
  if (!strcmp(module, "keyword")) {
    return keyword_names;
  }
  if (!strcmp(module, "textwrap")) {
    return textwrap_names;
  }
  if (!strcmp(module, "errno")) {
    return errno_names;
  }
  if (!strcmp(module, "token")) {
    return token_names;
  }
  if (!strcmp(module, "wave")) {
    return wave_names;
  }
  if (!strcmp(module, "hashlib")) {
    return hashlib_names;
  }
  if (!strcmp(module, "_sha3")) {
    return sha3_names;
  }
  if (!strcmp(module, "mimetypes")) {
    return mimetypes_names;
  }
  if (!strcmp(module, "_blake2")) {
    return blake2_names;
  }
  if (!strcmp(module, "sys")) {
    return sys_names;
  }
  if (!strcmp(module, "secrets")) {
    return secrets_names;
  }
  if (!strcmp(module, "hmac")) {
    return hmac_names;
  }
  if (!strcmp(module, "_hashlib")) {
    return hashlib_low_names;
  }
  if (!strcmp(module, "_md5")) {
    return md5_low_names;
  }
  if (!strcmp(module, "_sha1")) {
    return sha1_low_names;
  }
  if (!strcmp(module, "_sha2")) {
    return sha2_low_names;
  }
  if (!strcmp(module, "uuid")) {
    return uuid_names;
  }
  if (!strcmp(module, "zipfile")) {
    return zipfile_names;
  }
  if (!strcmp(module, "zipapp")) {
    return zipapp_names;
  }
  if (!strcmp(module, "tarfile")) {
    return tarfile_names;
  }
  if (!strcmp(module, "shutil")) {
    return shutil_names;
  }
  if (!strcmp(module, "plistlib")) {
    return plist_names;
  }
  if (!strcmp(module, "wsgiref")) {
    return wsgi_names;
  }
  if (!strcmp(module, "wsgiref.util")) {
    return wsgi_util_names;
  }
  if (!strcmp(module, "wsgiref.headers")) {
    return wsgi_header_names;
  }
  if (!strcmp(module, "sched")) {
    return sched_names;
  }
  if (!strcmp(module, "gettext")) {
    return gettext_names;
  }
  if (!strcmp(module, "xmlrpc")) {
    return rpc_names;
  }
  if (!strcmp(module, "xmlrpc.client")) {
    return rpc_client_names;
  }
  if (!strcmp(module, "dbm")) {
    return dbm_names;
  }
  if (!strcmp(module, "dbm.dumb")) {
    return dumb_names;
  }
  if (!strcmp(module, "shelve")) {
    return shelf_names;
  }
  if (!strcmp(module, "pyexpat") || !strcmp(module, "xml.parsers.expat")) {
    return expat_names;
  }
  if (!strcmp(module, "_elementtree")) {
    return accelerator_names;
  }
  if (!strcmp(module, "xml")) {
    return xml_names;
  }
  if (!strcmp(module, "xml.etree")) {
    return etree_names;
  }
  if (!strcmp(module, "xml.parsers")) {
    return parser_names;
  }
  if (!strcmp(module, "xml.etree.ElementTree")) {
    return tree_names;
  }
  if (!strcmp(module, "tokenize")) {
    return tokenize_names;
  }
  if (!strcmp(module, "_tokenize")) {
    return tokenizer_names;
  }
  if (!strcmp(module, "tabnanny")) {
    return tabnanny_names;
  }
  if (!strcmp(module, "nturl2path")) {
    return nturl2path_names;
  }
  if (!strcmp(module, "quopri")) {
    return quopri_names;
  }
  if (!strcmp(module, "reprlib")) {
    return reprlib_names;
  }
  if (!strcmp(module, "getopt")) {
    return getopt_names;
  }
  if (!strcmp(module, "graphlib")) {
    return graphlib_names;
  }
  if (!strcmp(module, "copy")) {
    return copy_names;
  }
  if (!strcmp(module, "copyreg")) {
    return copyreg_names;
  }
  return NULL;
}

static void collect(Python *p, Tree *n) {
  if (!p->scope->parent && is(n, "AnnAssign")) {
    p->module_annotations = 1;
    bind_name(p, "__annotations__", 0);
  }
  if (is(n, "ImportFrom")) {
    const char *const *exports = library_exports(text(n, "module"));
    if (exports && !strcmp(text(field(n, "names"), "name"), "*")) {
      for (size_t i = 0; exports[i]; i++) {
        bind_name(p, exports[i], 0);
      }
      return;
    }
    const char *suffix = tk_module(text(n, "module"));
    if (suffix) {
      p->uses_tk = 1;
      if (!strcmp(text(field(n, "names"), "name"), "*")) {
        const char *const *names = tk_names(suffix);
        if (!names) {
          unsupported(p, n, "wildcard Tk import");
        }
        for (size_t i = 0; names[i]; ++i) {
          bind_name(p, names[i], 0);
        }
        return;
      }
    }
  }
  if (is(n, "ImportFrom") && !strcmp(text(n, "module"), "asyncio")) {
    p->async_entry = 1;
  }
  if (is(n, "Import")) {
    for (Tree *a = field(n, "names"); a; a = more(a)) {
      if (tk_module(text(a, "name"))) {
        p->uses_tk = 1;
      }
      if (!strcmp(text(a, "name"), "asyncio")) {
        p->async_entry = 1;
      }
    }
  }
  if (function(n) || is(n, "ClassDef")) {
    bind_name(p, text(n, "name"), 0);
    return;
  }
  if (is(n, "Global") && !p->scope->parent) {
    return;
  }
  if (is(n, "Global") || is(n, "Nonlocal")) {
    for (Tree *v = field(n, "names"); v; v = more(v)) {
      bind_name(p, v->text, 1);
      lookup(p->scope, v->text)->global = is(n, "Global");
    }
    return;
  }
  if (is(n, "Name") && !is(field(n, "ctx"), "Load")) {
    bind_name(p, text(n, "id"), 0);
  }
  if (is(n, "MatchMapping") && field(n, "rest")) {
    bind_name(p, text(n, "rest"), 0);
  }
  if (is(n, "MatchAs") || is(n, "MatchStar") || is(n, "ExceptHandler")) {
    bind_name(p, text(n, "name"), 0);
  }
  if (is(n, "alias")) {
    const char *raw = field(n, "asname") ? text(n, "asname") : text(n, "name");
    const char *dot = field(n, "asname") ? NULL : strchr(raw, '.');
    bind_name(p, dot ? source_text(p->arena, raw, (size_t)(dot - raw)) : raw, 0);
  }
  for (Tree *item = n->child; item; item = item->next) {
    if (is(n, "comprehension") && !strcmp(item->field, "target")) {
      continue;
    }
    collect(p, item);
  }
}

/* A global declaration can create a binding even if the only assignment is
 * inside a function. Reserve its module slot before lowering nested scopes. */
static void collect_globals(Python *p, Tree *n) {
  if ((is(n, "Attribute") && !strcmp(text(n, "attr"), "__type_params__")) ||
      (is(n, "Constant") && is(field(n, "value"), "str") &&
       !strcmp(field(n, "value")->text, "\"__type_params__\""))) {
    p->uses_type_params = 1;
  }
  if (is(n, "Attribute") && !strcmp(text(n, "attr"), "__annotations__")) {
    p->uses_annotations = 1;
  }
  if (is(n, "Import") || is(n, "ImportFrom")) {
    for (Tree *a = field(n, "names"); a; a = more(a)) {
      const char *module = is(n, "Import") ? text(a, "name") : text(n, "module");
      if (!strcmp(module, "builtins")) {
        p->uses_builtins = 1;
      }
    }
  }
  if (is(n, "Call") && is(field(n, "func"), "Name") && !field(n, "args") &&
      !field(n, "keywords")) {
    const char *id = text(field(n, "func"), "id");
    if (!strcmp(id, "globals") || !strcmp(id, "locals") || !strcmp(id, "vars") ||
        !strcmp(id, "dir")) {
      p->uses_namespace = 1;
    }
  }
  if (is(n, "Global")) {
    for (Tree *name = field(n, "names"); name; name = more(name)) {
      bind_name(p, name->text, 0);
    }
  }
  for (Tree *child = n->child; child; child = child->next) {
    collect_globals(p, child);
  }
}

static void declarations(Python *p, Tree *body) {
  for (Tree *n = body; n; n = more(n)) {
    if (!p->scope->parent) {
      collect_globals(p, n);
    }
    collect(p, n);
  }
  for (Binding *b = p->scope->bindings; b; b = b->next) {
    if (!b->outer) {
      emit(p, "let $v_%s;\n", b->name);
    }
  }
}

static void expr(Python *, Tree *);
static void block(Python *, Tree *);
static void define(Python *, Tree *, int);

static int name_bound(Python *p, const char *id) {
  for (ScopePy *s = p->scope; s; s = s->parent) {
    if ((!s->class_name || s == p->scope) && lookup(s, id)) {
      return 1;
    }
  }
  return 0;
}

static const char *const exceptions[] = {"ArithmeticError",
                                         "AssertionError",
                                         "AttributeError",
                                         "BaseException",
                                         "BaseExceptionGroup",
                                         "BlockingIOError",
                                         "BrokenPipeError",
                                         "BufferError",
                                         "BytesWarning",
                                         "ChildProcessError",
                                         "ConnectionAbortedError",
                                         "ConnectionError",
                                         "ConnectionRefusedError",
                                         "ConnectionResetError",
                                         "DeprecationWarning",
                                         "EOFError",
                                         "EncodingWarning",
                                         "EnvironmentError",
                                         "Exception",
                                         "ExceptionGroup",
                                         "FileExistsError",
                                         "FileNotFoundError",
                                         "FloatingPointError",
                                         "FutureWarning",
                                         "GeneratorExit",
                                         "IOError",
                                         "ImportError",
                                         "ImportWarning",
                                         "IndentationError",
                                         "IndexError",
                                         "InterruptedError",
                                         "IsADirectoryError",
                                         "KeyError",
                                         "KeyboardInterrupt",
                                         "LookupError",
                                         "MemoryError",
                                         "ModuleNotFoundError",
                                         "NameError",
                                         "NotADirectoryError",
                                         "NotImplementedError",
                                         "OSError",
                                         "OverflowError",
                                         "PendingDeprecationWarning",
                                         "PermissionError",
                                         "ProcessLookupError",
                                         "PythonFinalizationError",
                                         "RecursionError",
                                         "ReferenceError",
                                         "ResourceWarning",
                                         "RuntimeError",
                                         "RuntimeWarning",
                                         "StopAsyncIteration",
                                         "StopIteration",
                                         "SyntaxError",
                                         "SyntaxWarning",
                                         "SystemError",
                                         "SystemExit",
                                         "TabError",
                                         "TimeoutError",
                                         "TypeError",
                                         "UnboundLocalError",
                                         "UnicodeDecodeError",
                                         "UnicodeEncodeError",
                                         "UnicodeError",
                                         "UnicodeTranslateError",
                                         "UnicodeWarning",
                                         "UserWarning",
                                         "ValueError",
                                         "Warning",
                                         "ZeroDivisionError"};

/* Bind the actual intrinsic values. A user binding named len, for example,
 * must not affect an explicit import of builtins.len. */
static void builtins_module(Python *p) {
  emit(p,
       "const $builtins = {__name__: 'builtins', None: null, True: true, False: false, "
       "__debug__: true, object: $baseObject, type: $pythonType,");
  for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++) {
    const char *key = builtins[i];
    emit(p, "%s:$%s,", key, !strcmp(key, "iter") ? "iterator" : key);
  }
  for (size_t i = 0; i < sizeof extra_builtins / sizeof *extra_builtins; i++) {
    const char *key = extra_builtins[i];
    if (strcmp(key, "AttributeError")) {
      emit(p, "%s:$py_%s,", key, key);
    }
  }
  for (size_t i = 0; i < sizeof exceptions / sizeof *exceptions; i++) {
    emit(p, "%s:$errors.types.%s,", exceptions[i], exceptions[i]);
  }
  emit(p, "};\n");
}

static void name_ref(Python *p, Tree *n) {
  const char *id = text(n, "id");
  if (p->scope->class_name && lookup(p->scope, id)) {
    emit(p, "$v_%s.$members.%s.value", p->scope->class_name, id);
    return;
  }
  if (name_bound(p, id)) {
    if (p->lazy_type) {
      emit(p, "$lib__typing.$resolve('%s',$v_%s)", id, id);
    } else {
      emit(p, "$v_%s", id);
    }
    return;
  }
  if (!strcmp(id, "object") || !strcmp(id, "type")) {
    emit(p, "%s", !strcmp(id, "type") ? "$pythonType" : "$baseObject");
    return;
  }
  if (!strcmp(id, "iter")) {
    emit(p, "$iterator");
    return;
  }
  if (!strcmp(id, "__name__")) {
    emit(p, "$moduleName");
    return;
  }
  for (size_t i = 0; i < sizeof exceptions / sizeof *exceptions; i++) {
    if (!strcmp(id, exceptions[i])) {
      emit(p, "$errors.types.%s", id);
      return;
    }
  }
  for (size_t i = 0; i < sizeof builtins / sizeof *builtins; i++) {
    if (!strcmp(id, builtins[i])) {
      emit(p, "$%s", id);
      return;
    }
  }
  for (size_t i = 0; i < sizeof extra_builtins / sizeof *extra_builtins; i++) {
    if (!strcmp(id, extra_builtins[i])) {
      emit(p, "$py_%s", id);
      return;
    }
  }
  if (p->lazy_type) {
    emit(p, "$lib__typing.$resolve('%s',undefined)", id);
    return;
  }
  source_error(p->source, n->offset, "Python: unknown name '%s'", id);
}

static void list(Python *p, Tree *n) {
  for (; n; n = more(n)) {
    expr(p, n);
    if (more(n)) {
      emit(p, ",");
    }
  }
}

static void target(Python *p, Tree *n) {
  if (is(n, "Name")) {
    emit(p, "$v_%s", text(n, "id"));
  } else if (is(n, "Attribute")) {
    expr(p, field(n, "value"));
    emit(p, ".%s", text(n, "attr"));
  } else if (is(n, "Tuple") || is(n, "List")) {
    emit(p, "[");
    for (Tree *v = field(n, "elts"); v; v = more(v)) {
      target(p, v);
      if (more(v)) {
        emit(p, ",");
      }
    }
    emit(p, "]");
  } else if (is(n, "Starred")) {
    emit(p, "...");
    target(p, field(n, "value"));
  } else {
    unsupported(p, n, "assignment target");
  }
}

static const char *operator_name(Python *p, Tree *op) {
  static const struct {
    const char *name, *symbol;
  } operators[] = {
      {"Add", "+"},        {"Sub", "-"},       {"Mult", "*"},       {"MatMult", "@"},
      {"Div", "/"},        {"FloorDiv", "//"}, {"Mod", "%"},        {"Pow", "**"},
      {"BitOr", "|"},      {"BitXor", "^"},    {"BitAnd", "&"},     {"LShift", "<<"},
      {"RShift", ">>"},    {"Eq", "=="},       {"NotEq", "!="},     {"Lt", "<"},
      {"LtE", "<="},       {"Gt", ">"},        {"GtE", ">="},       {"Is", "is"},
      {"IsNot", "is not"}, {"In", "in"},       {"NotIn", "not in"}, {"UAdd", "+"},
      {"USub", "-"},       {"Invert", "~"}};

  for (size_t i = 0; i < sizeof operators / sizeof *operators; i++) {
    if (is(op, operators[i].name)) {
      return operators[i].symbol;
    }
  }
  unsupported(p, op, "operator");
}

int python_operator_guard(const char *name, size_t length, int compare) {
  if (!compare) {
    static const char *const bits[] = {"&", "|", "^", "<<", ">>"};
    for (unsigned i = 0; i < sizeof bits / sizeof *bits; ++i) {
      if (length == strlen(bits[i]) && !memcmp(name, bits[i], length)) {
        return ZX_GUARD_BIT_AND + i;
      }
    }
  }
  static const char *const operators[] = {"+",  "-",  "*", "/",  "//", "%",
                                          "==", "!=", "<", "<=", ">",  ">="};
  for (int i = compare ? ZX_GUARD_EQ : 0; i < (compare ? ZX_GUARD_TRUTH : ZX_GUARD_EQ);
       i++) {
    if (length == strlen(operators[i]) && !memcmp(name, operators[i], length)) {
      return i;
    }
  }
  return -1;
}

/* Decide literal integer subtrees before selecting the dynamic operator
   library. User-defined operators, floats, large integers and errors keep
   the original dispatch. Limit work on deep, partially constant trees. */
static int constant_integer(Python *p, Tree *n, unsigned depth, double *out) {
  if (!depth) {
    return 0;
  }
  if (is(n, "Constant")) {
    Tree *value = field(n, "value");
    if (!is(value, "int")) {
      return 0;
    }
    unsigned long long x = strtoull(value->text, NULL, 10);
    if (x > 9007199254740991ULL) {
      return 0;
    }
    *out = (double)x;
    return 1;
  }
  if (is(n, "UnaryOp")) {
    Tree *op = field(n, "op");
    if ((!is(op, "USub") && !is(op, "UAdd")) ||
        !constant_integer(p, field(n, "operand"), depth - 1, out)) {
      return 0;
    }
    if (is(op, "USub")) {
      *out = -*out;
    }
    return 1;
  }
  double x, y;
  if (!is(n, "BinOp") || !constant_integer(p, field(n, "left"), depth - 1, &x) ||
      !constant_integer(p, field(n, "right"), depth - 1, &y)) {
    return 0;
  }
  const char *name = operator_name(p, field(n, "op"));
  int op = python_operator_guard(name, strlen(name), 0);
  if (op < 0 || op == ZX_GUARD_DIV || op == ZX_GUARD_FLOOR_DIV ||
      op == ZX_GUARD_FLOOR_MOD) {
    return 0;
  }
  return zx_guard_number(op, x, y, out);
}

static void comparison(Python *p, Tree *n) {
  Tree *op = field(n, "ops"), *rhs = field(n, "comparators");
  int chain = more(op) != NULL;
  if (chain) {
    emit(p, "(()=>{let $left=");
  } else {
    emit(p, "$compare(\"%s\",", operator_name(p, op));
  }
  expr(p, field(n, "left"));
  for (; op; op = more(op), rhs = more(rhs)) {
    if (chain) {
      emit(p, ";if(!$compare(\"%s\",$left,$left=", operator_name(p, op));
    } else {
      emit(p, ",");
    }
    expr(p, rhs);
    emit(p, chain ? "))return false;" : ")");
  }
  if (chain) {
    emit(p, "return true;})()");
  }
}

static void arguments(Python *p, Tree *n, int prefix) {
  Tree *args = field(n, "args"), *kw = field(n, "keywords");
  if (prefix && (args || kw)) {
    emit(p, ",");
  }
  list(p, args);
  if (kw) {
    emit(p, "%s{$keywords:{", args ? "," : "");
    for (; kw; kw = more(kw)) {
      if (field(kw, "arg")) {
        emit(p, "%s:", text(kw, "arg"));
      } else {
        emit(p, "...$object(");
      }
      expr(p, field(kw, "value"));
      if (!field(kw, "arg")) {
        emit(p, ")");
      }
      emit(p, ",");
    }
    emit(p, "}}");
  }
}

/* A sole generator argument to a known synchronous builtin cannot escape.
   Keep the producer and its consumer in one scope and preserve early exits. */
typedef struct {
  const char *name, *initial, *before, *after, *finish;
} PyConsumer;

static const PyConsumer consumers[] = {
    {"sum", "0", "$out=$binary('+',$out,", ");", ""},
    {"any", "false", "if($bool(", "))return true;", ""},
    {"all", "true", "if(!$bool(", "))return false;", ""},
    {"list", "[]", "$method($out,'append',", ");", ""},
    {"tuple", "[]", "$method($out,'append',", ");", "$out.$tuple=true;"},
    {"set", "$set()", "$out.add(", ");", ""},
};

static void comp(Python *, Tree *, const PyConsumer *);

/* Optimized Python function scopes expose a fresh, insertion-ordered
 * snapshot on every call. Unassigned slots are not part of the mapping. */
static void local_names(Python *p, int names_only) {
  if (!p->scope->parent) {
    emit(p, names_only ? "Object.keys($globals()).sort()" : "$globals()");
    return;
  }
  size_t count = 0;
  for (Binding *b = p->scope->bindings; b; b = b->next) {
    count++;
  }
  Binding **ordered = source_alloc(p->arena, (count + 1) * sizeof *ordered);
  size_t used = 0;
  for (Binding *b = p->scope->bindings; b; b = b->next) {
    if (!b->outer || b->parameter) {
      ordered[used++] = b;
    }
  }
  if (names_only) {
    emit(p, "Array.from(");
  }
  emit(p, "$localNames([");
  while (used) {
    const char *name = ordered[--used]->name;
    emit(p, "['%s',$v_%s],", name, name);
  }
  emit(p, "])");
  if (names_only) {
    emit(p, ".keys()).sort()");
  }
}

/* One module mapping shared by globals(), locals() and vars() at module
 * scope. Accessors read and update the actual exported bindings. */
static void global_names(Python *p, ScopePy *module) {
  emit(p, "const $namespace = {__name__: $moduleName};\n");
  for (Binding *b = module->bindings; b; b = b->next) {
    emit(p,
         "function $publish_%s() {\n"
         "  if ($v_%s === undefined) { delete $namespace['%s']; }\n"
         "  else if (!Object.hasOwn($namespace, '%s')) {\n"
         "    Object.defineProperty($namespace, '%s', {enumerable: true, configurable: "
         "true,\n"
         "      get: () => $v_%s, set: (value) => { $v_%s = value; }});\n"
         "  }\n}\n",
         b->name, b->name, b->name, b->name, b->name, b->name, b->name);
  }
  emit(p, "function $globals() {\n");
  for (Binding *b = module->bindings; b; b = b->next) {
    emit(p, "  $publish_%s();\n", b->name);
  }
  emit(p, "  return $namespace;\n}\n");
}

/* A previously returned globals dictionary must observe later bindings,
 * including stores through a global declaration in an inner function. */
static void publish_name(Python *p, const char *name) {
  if (p->uses_namespace) {
    Binding *b = lookup(p->scope, name);
    if (b && (!p->scope->parent || b->global)) {
      emit(p, "$publish_%s();", name);
    }
  }
}

static void call(Python *p, Tree *n) {
  Tree *fn = field(n, "func"), *arg = field(n, "args");
  if (is(fn, "Name") && !arg && !field(n, "keywords") &&
      !name_bound(p, text(fn, "id"))) {
    const char *id = text(fn, "id");
    if (!strcmp(id, "globals")) {
      emit(p, "$globals()");
      return;
    }
    if (!strcmp(id, "locals") || !strcmp(id, "vars") || !strcmp(id, "dir")) {
      local_names(p, !strcmp(id, "dir"));
      return;
    }
  }
  if (is(fn, "Name") && is(arg, "GeneratorExp") && !more(arg) &&
      !field(n, "keywords") && !name_bound(p, text(fn, "id"))) {
    for (size_t i = 0; i < sizeof consumers / sizeof *consumers; i++) {
      if (!strcmp(text(fn, "id"), consumers[i].name)) {
        comp(p, arg, &consumers[i]);
        return;
      }
    }
  }
  if (p->derived_method && is(fn, "Name") && !strcmp(text(fn, "id"), "super") &&
      !field(n, "args") && !field(n, "keywords") && !name_bound(p, "super")) {
    emit(p, "$super");
    return;
  }
  int run = (is(fn, "Attribute") && p->asyncio && !strcmp(text(fn, "attr"), "run") &&
             !strcmp(text(field(fn, "value"), "id"), p->asyncio)) ||
            (is(fn, "Name") && p->run_async && !strcmp(text(fn, "id"), p->run_async));
  if (run) {
    emit(p, "(await ");
  }
  if (is(fn, "Attribute")) {
    const char *attr = text(fn, "attr");
    int codec = !strcmp(attr, "encode") || !strcmp(attr, "decode");
    int tk = p->uses_tk && !codec;
    emit(p, codec ? "$codecMethod(" : tk ? "$tkAttribute(" : "$method(");
    expr(p, field(fn, "value"));
    emit(p, ",\"%s\"", attr);
    if (tk) {
      emit(p, ",true)(");
    }
    arguments(p, n, !tk);
  } else {
    expr(p, fn);
    emit(p, "(");
    arguments(p, n, 0);
  }
  emit(p, run ? "))" : ")");
}

/* A direct use of the builtin with fixed arity needs only its induction
   values. Keep evaluation left to right, including for empty ranges. */
static int range_call(Python *p, Tree *iter) {
  if (!is(iter, "Call") || field(iter, "keywords")) {
    return 0;
  }
  Tree *fn = field(iter, "func");
  return is(fn, "Name") && !strcmp(text(fn, "id"), "range") && !name_bound(p, "range");
}

static int range_arity(Tree *args) {
  int n = 0;
  for (Tree *arg = args; arg; arg = more(arg)) {
    if (is(arg, "Starred") || ++n > 3) {
      return 0;
    }
  }
  return n;
}

static const char *range_arg(int n, int i) {
  return n == 1 || i == 1 ? "stop" : i == 0 ? "start" : "step";
}

static void range_loop(Python *p, Tree *args, int n, unsigned id, int parameters) {
  if (!parameters) {
    int i = 0;
    for (Tree *arg = args; arg; arg = more(arg)) {
      emit(p, "let $%s%u=", range_arg(n, i++), id);
      expr(p, arg);
      emit(p, ";");
    }
  }
  /* Preserve constructor coercions and exceptions for dynamic operands. */
  int guards = 0, i = 0;
  for (Tree *arg = args; arg; arg = more(arg), i++) {
    Tree *v = field(arg, "value");
    if (is(arg, "Constant") && is(v, "int") &&
        strtoull(v->text, NULL, 10) <= 9007199254740991ULL) {
      continue;
    }
    if (!guards && n == 2) {
      emit(p, "let $step%u=1;", id);
    }
    emit(p, "%stypeof $%s%u!=='number'", guards++ ? "||" : "if(", range_arg(n, i), id);
  }
  if (n == 3) {
    emit(p, "%s$step%u===0", guards++ ? "||" : "if(", id);
  }
  if (guards) {
    emit(p, "){const $r%u=$range(", id);
    for (i = 0; i < n; i++) {
      emit(p, "%s$%s%u", i ? "," : "", range_arg(n, i), id);
    }
    emit(p, ");");
    for (i = 0; i < n; i++) {
      const char *name = range_arg(n, i);
      emit(p, "$%s%u=$r%u.%s;", name, id, id, name);
    }
    /* The constructor widens even the implicit unit step when the start
       is a BigInt. Keep that step for counted loops and comprehensions. */
    if (n == 2) {
      emit(p, "$step%u=$r%u.step;", id, id);
    }
    emit(p, "}");
  }
  emit(p, "for(let $tmp%u=", id);
  if (n == 1) {
    emit(p, "0;");
  } else {
    emit(p, "$start%u;", id);
  }
  if (n == 3) {
    emit(p, "$step%u>0?$tmp%u<$stop%u:$tmp%u>$stop%u;$tmp%u+=$step%u){", id, id, id, id,
         id, id, id);
  } else if (n == 2 && guards) {
    emit(p, "$tmp%u<$stop%u;$tmp%u+=$step%u){", id, id, id, id);
  } else {
    emit(p, "$tmp%u<$stop%u;$tmp%u+=1){", id, id, id);
  }
}

static void comp(Python *p, Tree *n, const PyConsumer *consumer) {
  int generator = !consumer && is(n, "GeneratorExp"), dict = is(n, "DictComp"),
      set = is(n, "SetComp");
  Tree *first = field(n, "generators"), *outer = field(first, "iter");
  /* Evaluate the first iterable in the enclosing scope. A generator must
     also validate its outer range before the first next() call. */
  int bounds =
      !generator && range_call(p, outer) ? range_arity(field(outer, "args")) : 0;
  unsigned outer_id = bounds ? ++p->serial : 0;
  emit(p, generator ? "$generatorTypes.mark((function*(" : "((");
  if (bounds) {
    for (int i = 0; i < bounds; i++) {
      emit(p, "%s$%s%u", i ? "," : "", range_arg(bounds, i), outer_id);
    }
  } else {
    emit(p, "$outer");
  }
  emit(p, generator ? "){" : ")=>{let $out=");
  if (!generator) {
    emit(p, "%s;",
         consumer ? consumer->initial
         : dict   ? "$dict()"
         : set    ? "$set()"
                  : "[]");
  }
  ScopePy local = {.parent = p->scope};
  p->scope = &local;
  for (Tree *g = first; g; g = more(g)) {
    if (strcmp(text(g, "is_async"), "0")) {
      unsupported(p, g, "async comprehension");
    }
    Tree *iter = field(g, "iter"), *args = field(iter, "args");
    int arity = g == first ? bounds : range_call(p, iter) ? range_arity(args) : 0;
    unsigned id = g == first && bounds ? outer_id : ++p->serial;
    if (arity) {
      range_loop(p, args, arity, id, g == first);
    } else {
      emit(p, "for(const $tmp%u of $iter(", id);
      if (g == first) {
        emit(p, "$outer");
      } else {
        expr(p, iter);
      }
      emit(p, ")){");
    }
    emit(p, "let ");
    target(p, field(g, "target"));
    emit(p, "=$tmp%u;", id);
    collect(p, field(g, "target"));
    for (Tree *test = field(g, "ifs"); test; test = more(test)) {
      emit(p, "if(!$bool(");
      expr(p, test);
      emit(p, "))continue;");
    }
  }
  if (dict) {
    emit(p, "$put($out,");
    expr(p, field(n, "key"));
    emit(p, ",");
    expr(p, field(n, "value"));
  } else {
    emit(p, "%s",
         consumer    ? consumer->before
         : generator ? "yield ("
         : set       ? "$out.add("
                     : "$method($out,'append',");
    expr(p, field(n, "elt"));
  }
  emit(p, "%s", consumer ? consumer->after : ");");
  for (Tree *g = first; g; g = more(g)) {
    emit(p, "}");
  }
  if (consumer) {
    emit(p, "%s", consumer->finish);
  }
  p->scope = local.parent;
  emit(p, generator ? "})(" : "return $out;})(");
  if (bounds) {
    list(p, field(outer, "args"));
  } else {
    expr(p, outer);
  }
  emit(p, generator ? "))" : ")");
}

/* Direct attribute calls already dispatch through $method. Only link the
 * receiver binding code for a method that is read as a value. */
static const char *method_receivers(const char *name) {
  static const struct {
    const char *name, *types;
  } methods[] = {{"__repr__", "dict"},     {"__ior__", "dict"},
                 {"__ror__", "dict"},      {"__or__", "dict"},
                 {"__eq__", "dict"},       {"__len__", "dict"},
                 {"__reversed__", "dict"}, {"__iter__", "dict"},
                 {"__contains__", "dict"}, {"__delitem__", "dict"},
                 {"__setitem__", "dict"},  {"__getitem__", "dict"},
                 {"append", "list"},       {"clear", "list dict"},
                 {"copy", "list dict"},    {"count", "list tuple"},
                 {"extend", "list"},       {"insert", "list"},
                 {"pop", "list dict"},     {"reverse", "list"},
                 {"sort", "list"},         {"get", "dict"},
                 {"popitem", "dict"},      {"fromkeys", "dict"},
                 {"items", "dict"},        {"keys", "dict"},
                 {"setdefault", "dict"},   {"update", "dict"},
                 {"values", "dict"},       {"add", "set"},
                 {"discard", "set"},       {"hex", "bytes bytearray memoryview"},
                 {"join", "str bytes"},    {"splitlines", "str bytes"},
                 {"encode", "str"},        {"decode", "bytes bytearray"},
                 {"endswith", "str"},      {"find", "str"},
                 {"islower", "str"},       {"isupper", "str"},
                 {"lower", "str"},         {"replace", "str"},
                 {"split", "str"},         {"startswith", "str"},
                 {"strip", "str"},         {"upper", "str"}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    if (!strcmp(name, methods[i].name)) {
      return methods[i].types;
    }
  }
  return NULL;
}

/* CPython keeps float literals in the code object's constant table. Preserve
 * that identity while arithmetic and explicit float conversions allocate their
 * own results. Compare binary payloads so positive and negative zero differ. */
static void float_constant(Python *p, const char *text, int negative) {
  double number = strtod(text, NULL);
  if (negative) {
    number = -number;
  }
  FloatConstant *constant = p->floats;
  while (constant && memcmp(&constant->number, &number, sizeof number)) {
    constant = constant->next;
  }
  if (!constant) {
    constant = source_alloc(p->arena, sizeof *constant);
    *constant = (FloatConstant){.text = text,
                                .number = number,
                                .id = p->serial++,
                                .negative = negative,
                                .next = p->floats};
    p->floats = constant;
  }
  emit(p, "$floatConst%u", constant->id);
}

static void expr(Python *p, Tree *n) {
  if (!n) {
    emit(p, "null");
    return;
  }
  Tree *value = field(n, "value"), *op = field(n, "op");
  if (is(n, "Constant") || is(n, "MatchSingleton")) {
    if (is(value, "complex")) {
      emit(p, "$complex(...%s)", value->text);
      return;
    }
    if (is(value, "ellipsis")) {
      emit(p, "$Ellipsis");
      return;
    }
    if (is(value, "bytes")) {
      emit(p, "$bytes(%s)", value->text);
      return;
    }
    if (is(value, "float")) {
      float_constant(p, value->text, 0);
      return;
    }
    int big = is(value, "int") && strtoull(value->text, NULL, 10) > 9007199254740991ULL;
    emit(p, "%s%s", value->text, big ? "n" : "");
  } else if (is(n, "Name")) {
    name_ref(p, n);
  } else if (is(n, "BinOp")) {
    double folded;
    if (constant_integer(p, n, 24, &folded)) {
      emit(p, "(%lld)", (long long)folded);
      return;
    }
    if (is(op, "BitOr")) {
      emit(p, "$typeOr(");
    } else {
      emit(p, "$binary(\"%s\",", operator_name(p, op));
    }
    expr(p, field(n, "left"));
    emit(p, ",");
    expr(p, field(n, "right"));
    emit(p, ")");
  } else if (is(n, "UnaryOp")) {
    if (is(op, "USub") || is(op, "UAdd")) {
      /* Built-in numeric literals have no user-defined unary method. Keep
         the sign visible to the common constant folder, including -0.0. */
      Tree *operand = field(n, "operand"), *literal = field(operand, "value");
      if (is(operand, "Constant") && (is(literal, "int") || is(literal, "float"))) {
        if (is(literal, "float")) {
          float_constant(p, literal->text, is(op, "USub"));
          return;
        }
        int negate =
            is(op, "USub") && !(is(literal, "int") && !strcmp(literal->text, "0"));
        emit(p, negate ? "(-" : "(");
        expr(p, operand);
        emit(p, ")");
        return;
      }
      emit(p, "$numberUnary('%s',", operator_name(p, op));
      expr(p, field(n, "operand"));
      emit(p, ")");
      return;
    }
    if (is(op, "Invert")) {
      emit(p, "$numberUnary('~',");
      expr(p, field(n, "operand"));
      emit(p, ")");
      return;
    }
    emit(p, "(%s(", is(op, "Not") ? "!$bool" : operator_name(p, op));
    expr(p, field(n, "operand"));
    emit(p, "))");
  } else if (is(n, "Compare")) {
    comparison(p, n);
  } else if (is(n, "BoolOp")) {
    emit(p, "(()=>{let $x;");
    for (Tree *v = field(n, "values"); v; v = more(v)) {
      emit(p, "$x=");
      expr(p, v);
      emit(p, ";");
      if (more(v)) {
        emit(p, "if(%s$bool($x))return $x;", is(op, "And") ? "!" : "");
      }
    }
    emit(p, "return $x;})()");
  } else if (is(n, "IfExp")) {
    emit(p, "($bool(");
    expr(p, field(n, "test"));
    emit(p, ")?");
    expr(p, field(n, "body"));
    emit(p, ":");
    expr(p, field(n, "orelse"));
    emit(p, ")");
  } else if (is(n, "NamedExpr")) {
    emit(p, "(");
    target(p, field(n, "target"));
    emit(p, "=");
    expr(p, value);
    emit(p, ")");
  } else if (is(n, "Call")) {
    call(p, n);
  } else if (is(n, "Attribute")) {
    /* A saved C callback can reach this scope through a parameter, even when
       the calling module is the only one that imports its provider. */
    emit(p, "$zxAttribute(");
    const char *attr = text(n, "attr"), *types = method_receivers(attr);
    if (types) {
      int codec = !strcmp(attr, "encode") || !strcmp(attr, "decode");
      emit(p, "$readAttribute(");
      expr(p, value);
      emit(p, ",'%s','%s',%s%s)", attr, types, codec ? "$codecMethod" : "$method",
           p->uses_tk ? ",$tkAttribute" : "");
    } else {
      emit(p, p->uses_tk ? "$tkAttribute(" : "(");
      expr(p, value);
      emit(p, p->uses_tk ? ",\"%s\")" : ").%s", attr);
    }
    emit(p, ")");
  } else if (is(n, "Subscript")) {
    Tree *index = field(n, "slice");
    const char *id = is(value, "Name") ? text(value, "id") : "";
    int generic =
        (!strcmp(id, "list") || !strcmp(id, "dict") || !strcmp(id, "set") ||
         !strcmp(id, "tuple") || !strcmp(id, "frozenset") || !strcmp(id, "type")) &&
        !name_bound(p, id);
    emit(p, generic ? "$genericAlias(" : is(index, "Slice") ? "$slice(" : "$get(");
    expr(p, value);
    emit(p, ",");
    if (is(index, "Slice")) {
      expr(p, field(index, "lower"));
      emit(p, ",");
      expr(p, field(index, "upper"));
      emit(p, ",");
      expr(p, field(index, "step"));
    } else {
      expr(p, index);
    }
    emit(p, ")");
  } else if (is(n, "Slice")) {
    emit(p, "$py_slice(");
    expr(p, field(n, "lower"));
    emit(p, ",");
    expr(p, field(n, "upper"));
    emit(p, ",");
    expr(p, field(n, "step"));
    emit(p, ")");
  } else if (is(n, "List") || is(n, "Tuple") || is(n, "Set")) {
    emit(p, is(n, "Set") ? "$set([" : is(n, "Tuple") ? "$tuple([" : "[");
    list(p, field(n, "elts"));
    emit(p, is(n, "List") ? "]" : "])");
  } else if (is(n, "Starred")) {
    emit(p, "...$iter(");
    expr(p, value);
    emit(p, ")");
  } else if (is(n, "Dict")) {
    /* CPython 3.13.5 builds bounded groups of up to 17 pairs before
       merging them. Small groups evaluate all pairs before hashing. */
    emit(p, "(()=>{let $literal=null;");
    Tree *k = field(n, "keys"), *v = field(n, "values");
    while (k) {
      if (is(k, "NoneType")) {
        emit(p, "if($literal===null)$literal=$dict();$dictUnpack($literal,");
        expr(p, v);
        emit(p, ");");
        k = more(k);
        v = more(v);
        continue;
      }
      int count = 0;
      for (Tree *part = k; part && !is(part, "NoneType") && count < 17;
           part = more(part)) {
        count++;
      }
      emit(p, "{const $chunk=");
      if (count <= 15) {
        emit(p, "$dict([");
      } else {
        emit(p, "(()=>{const $chunk=$dict();");
      }
      for (int i = 0; i < count; i++, k = more(k), v = more(v)) {
        if (count <= 15) {
          if (i) {
            emit(p, ",");
          }
          emit(p, "[");
        } else {
          emit(p, "$put($chunk,");
        }
        expr(p, k);
        emit(p, ",");
        expr(p, v);
        emit(p, count <= 15 ? "]" : ");");
      }
      emit(p, count <= 15 ? "]);" : "return $chunk;})();");
      emit(p, "if($literal===null)$literal=$chunk;else $dictUnpack($literal,$chunk);}");
    }
    emit(p, "return $literal===null?$dict():$literal;})()");
  } else if (comprehension(n)) {
    comp(p, n, NULL);
  } else if (is(n, "Lambda")) {
    define(p, n, 0);
  } else if (is(n, "Await") || is(n, "Yield") || is(n, "YieldFrom")) {
    emit(p, is(n, "Await") ? "(await " : is(n, "Yield") ? "(yield " : "(yield* ");
    expr(p, value);
    emit(p, ")");
  } else if (is(n, "JoinedStr")) {
    emit(p, "[ ");
    list(p, field(n, "values"));
    emit(p, "].join('')");
  } else if (is(n, "FormattedValue")) {
    emit(p, "$format(");
    expr(p, value);
    emit(p, ",%s,", text(n, "conversion"));
    expr(p, field(n, "format_spec"));
    emit(p, ")");
  } else {
    unsupported(p, n, "expression");
  }
}

static int yields(Tree *body) {
  for (Tree *n = body; n; n = n->next) {
    if (is(n, "Yield") || is(n, "YieldFrom")) {
      return 1;
    }
    if (!function(n) && !is(n, "ClassDef") && yields(n->child)) {
      return 1;
    }
  }
  return 0;
}

enum {
  PLAIN_FUNCTION,
  INSTANCE_METHOD,
  STATIC_METHOD,
  CLASS_METHOD,
  PROPERTY_GET,
  PROPERTY_SET
};

/* Bind a class method to the class used for lookup, including subclasses.
   Leave locally shadowed decorator names to ordinary expression lowering. */
static int method_binding(Python *p, Tree *n) {
  Tree *dec = field(n, "decorator_list");
  if (is(dec, "Name") && !name_bound(p, text(dec, "id"))) {
    if (!strcmp(text(dec, "id"), "property")) {
      return PROPERTY_GET;
    }
    if (!strcmp(text(dec, "id"), "staticmethod")) {
      return STATIC_METHOD;
    }
    if (!strcmp(text(dec, "id"), "classmethod")) {
      return CLASS_METHOD;
    }
  }
  if (is(dec, "Attribute") && !strcmp(text(dec, "attr"), "setter") &&
      is(field(dec, "value"), "Name") &&
      !strcmp(text(field(dec, "value"), "id"), text(n, "name"))) {
    return PROPERTY_SET;
  }
  return INSTANCE_METHOD;
}

static void annotation(Python *p, Tree *value) {
  if (is(value, "str")) {
    /* The grammar encoded a deferred annotation as a JSON string. */
    emit(p, "%s", value->text);
  } else {
    expr(p, value);
  }
}

static int has_annotations(Python *p, Tree *n) {
  Tree *args = field(n, "args");
  int annotated = p->uses_annotations || field(n, "returns") != NULL;
  for (Tree *a = args->child; a; a = a->next) {
    if (is(a, "arg") && field(a, "annotation")) {
      annotated = 1;
    }
  }
  return annotated;
}

static void function_annotations(Python *p, Tree *n) {
  Tree *args = field(n, "args");
  emit(p, "new Map([");
  /* CPython 3.13 visits regular parameters before positional-only ones. */
  const char *groups[] = {"args", "posonlyargs", "vararg", "kwonlyargs", "kwarg"};
  for (size_t i = 0; i < sizeof groups / sizeof *groups; ++i) {
    for (Tree *a = field(args, groups[i]); a; a = more(a)) {
      if (field(a, "annotation")) {
        emit(p, "['%s',", text(a, "arg"));
        annotation(p, field(a, "annotation"));
        emit(p, "],");
      }
    }
  }
  if (field(n, "returns")) {
    emit(p, "['return',");
    annotation(p, field(n, "returns"));
    emit(p, "]");
  }
  emit(p, "])");
}

static void lazy_type_expression(Python *p, Tree *value) {
  int outer = p->lazy_type;
  p->lazy_type = 1;
  expr(p, value);
  p->lazy_type = outer;
}

/* Type parameters have a lexical annotation scope. Bounds and defaults are
 * closures over that scope, including later definitions in the module. */
static void type_parameters(Python *p, Tree *params, ScopePy *scope) {
  scope->parent = p->scope;
  p->scope = scope;
  for (Tree *a = params; a; a = more(a)) {
    bind_name(p, text(a, "name"), 0);
  }
  for (Tree *a = params; a; a = more(a)) {
    const char *name = text(a, "name");
    Tree *bound = field(a, "bound"), *value = field(a, "default_value");
    emit(p, "const $v_%s=$lib__typing.$parameter($lib__typing.%s,'%s',", name, a->kind,
         name);
    if (bound) {
      emit(p, is(bound, "Tuple") ? "null,()=>" : "()=>");
      lazy_type_expression(p, bound);
      emit(p, is(bound, "Tuple") ? "," : ",null,");
    } else {
      emit(p, "null,null,");
    }
    if (value) {
      emit(p, "()=>");
      lazy_type_expression(p, value);
    } else {
      emit(p, "null");
    }
    emit(p, ",'infer');");
  }
  emit(p, "const $params=$tuple([");
  for (Tree *a = params; a; a = more(a)) {
    emit(p, "$v_%s,", text(a, "name"));
  }
  emit(p, "]);");
}

static void function_defaults(Python *p, int positional, Tree *defaults, Tree *kw) {
  emit(p, "[");
  for (int i = 0; i < positional - count(defaults); i++) {
    emit(p, "undefined,");
  }
  list(p, defaults);
  if (defaults && kw) {
    emit(p, ",");
  }
  for (; kw; kw = more(kw)) {
    if (is(kw, "NoneType")) {
      emit(p, "undefined");
    } else {
      expr(p, kw);
    }
    emit(p, ",");
  }
  emit(p, "]");
}

static void define(Python *p, Tree *n, int method) {
  Tree *args = field(n, "args"), *body = field(n, "body");
  int lambda = is(n, "Lambda"), generator = yields(body),
      async = is(n, "AsyncFunctionDef");
  Tree *groups[] = {field(args, "posonlyargs"), field(args, "args"),
                    field(args, "kwonlyargs")};
  int positional = count(groups[0]) + count(groups[1]);
  Tree *defaults = field(args, "defaults"), *kw = field(args, "kw_defaults");
  Tree *decorators = field(n, "decorator_list");
  if (method != PLAIN_FUNCTION && method != INSTANCE_METHOD) {
    decorators = more(decorators);
  }
  for (Tree *dec = decorators; dec; dec = more(dec)) {
    expr(p, dec);
    emit(p, "(");
  }
  emit(p, "(($fn)=>{$fn.$pythonFunction=true;return $fn;})(");
  Tree *params = field(n, "type_params");
  ScopePy parameters = {0};
  if (params) {
    /* Default arguments evaluate in the surrounding scope, before the
     * annotation scope introduces names that may shadow outer bindings. */
    emit(p, "(($outerDefaults)=>{");
    type_parameters(p, params, &parameters);
    emit(p, "const $generic=");
  } else if (p->uses_type_params) {
    emit(p, "(($fn)=>{$fn.__type_params__=$tuple([]);return $fn;})(");
  }
  int annotated = has_annotations(p, n);
  if (annotated) {
    /* Defaults are evaluated before annotations. Decorators see the finished
     * function, including its mutable annotation dictionary. */
    emit(p, "(($fn,$annotations)=>{$fn.__annotations__=$annotations;return $fn;})(");
  }
  if (generator && !async) {
    emit(p, "(($gen)=>(...$params)=>$generatorTypes.mark($gen(...$params)))(");
  }
  emit(p, "(($defaults)=>%sfunction%s(...$args){", async && generator ? "async " : "",
       generator ? "*" : "");
  if (async && !generator) {
    emit(p, "return $coroutine(async()=>{");
  }
  if (p->derived_method &&
      (method == INSTANCE_METHOD || method == PROPERTY_GET || method == PROPERTY_SET)) {
    emit(p, "const $super=$args[0].$super%zu;", p->derived_method->offset);
  }
  emit(p, "const $values=$bind($args,[");
  for (int j = 0; j < 3; j++) {
    for (Tree *a = groups[j]; a; a = more(a)) {
      emit(p, "'%s',", text(a, "arg"));
    }
  }
  emit(p, "],%d,%d,$defaults,%d,%d);", count(groups[0]), positional,
       field(args, "vararg") != NULL, field(args, "kwarg") != NULL);
  ScopePy local = {.parent = p->scope};
  p->scope = &local;
  unsigned loop = p->loop;
  p->loop = 0;
  int index = 0;
  for (Tree *a = args->child; a; a = a->next) {
    if (!is(a, "arg")) {
      continue;
    }
    const char *name = text(a, "arg");
    bind_name(p, name, 1);
    lookup(p->scope, name)->parameter = 1;
    if (a == field(args, "vararg")) {
      emit(p, "let $v_%s=$values.rest;", name);
    } else if (a == field(args, "kwarg")) {
      emit(p, "let $v_%s=$values.kw;", name);
    } else {
      emit(p, "let $v_%s=$values[%d];", name, index++);
    }
  }
  declarations(p, body);
  if (lambda) {
    emit(p, "return ");
    expr(p, body);
    emit(p, ";");
  } else {
    block(p, body);
    if (!generator) {
      emit(p, "return null;");
    }
  }
  if (async && !generator) {
    emit(p, "});");
  }
  p->scope = local.parent;
  p->loop = loop;
  emit(p, "})(");
  if (params) {
    emit(p, "$outerDefaults");
  } else {
    function_defaults(p, positional, defaults, kw);
  }
  emit(p, generator && !async ? "))" : ")");
  if (annotated) {
    emit(p, ",");
    function_annotations(p, n);
    emit(p, ")");
  }
  if (params) {
    p->scope = parameters.parent;
    emit(p, ";$generic.__type_params__=$params;return $generic;})(");
    function_defaults(p, positional, defaults, kw);
    emit(p, ")");
  } else if (p->uses_type_params) {
    emit(p, ")");
  }
  emit(p, ")");
  for (Tree *dec = decorators; dec; dec = more(dec)) {
    emit(p, ")");
  }
}

static void assign(Python *p, Tree *t, unsigned id) {
  if (is(t, "List") || is(t, "Tuple")) {
    Tree *items = field(t, "elts");
    int star = -1, index = 0;
    for (Tree *a = items; a; a = more(a), index++) {
      if (is(a, "Starred")) {
        star = index;
      }
    }
    unsigned unpack = ++p->serial;
    emit(p, "const $unpack%u=$unpack($tmp%u,%d,%d);", unpack, id, index, star);
    index = 0;
    for (Tree *a = items; a; a = more(a), index++) {
      unsigned part = ++p->serial;
      emit(p, "const $tmp%u=$unpack%u[%d];", part, unpack, index);
      assign(p, is(a, "Starred") ? field(a, "value") : a, part);
    }
  } else if (is(t, "Subscript")) {
    Tree *index = field(t, "slice");
    emit(p, is(index, "Slice") ? "$assignSlice(" : "$put(");
    expr(p, field(t, "value"));
    emit(p, ",");
    if (is(index, "Slice")) {
      expr(p, field(index, "lower"));
      emit(p, ",");
      expr(p, field(index, "upper"));
      emit(p, ",");
      expr(p, field(index, "step"));
    } else {
      expr(p, index);
    }
    emit(p, ",$tmp%u);", id);
  } else if (is(t, "Attribute")) {
    emit(p, "$writeAttr(");
    expr(p, field(t, "value"));
    emit(p, ",'%s',$tmp%u);", text(t, "attr"), id);
  } else {
    emit(p, "(");
    target(p, t);
    emit(p, "=$tmp%u);", id);
    if (is(t, "Name")) {
      publish_name(p, text(t, "id"));
    }
  }
}

/* A fresh, fixed-width tuple or list used only for unpacking has no
   observable identity. Finish every RHS expression before the first target
   store, then visit targets in source order, including repeated names and
   subscriptions whose addresses can depend on an earlier assignment. */
static int unpack_literal(Python *p, Tree *target, Tree *value) {
  if (more(target) || (!is(target, "Tuple") && !is(target, "List")) ||
      (!is(value, "Tuple") && !is(value, "List"))) {
    return 0;
  }
  Tree *targets = field(target, "elts"), *values = field(value, "elts");
  Tree *a = targets, *b = values;
  unsigned size = 0;
  while (a && b) {
    if (is(a, "Starred") || is(b, "Starred")) {
      return 0;
    }
    size++;
    a = more(a);
    b = more(b);
  }
  if (a || b) {
    return 0;
  }
  unsigned first = p->serial + 1;
  p->serial += size;
  unsigned id = first;
  for (b = values; b; b = more(b)) {
    emit(p, "const $tmp%u=", id++);
    expr(p, b);
    emit(p, ";");
  }
  for (a = targets; a; a = more(a)) {
    assign(p, a, first++);
  }
  return 1;
}

static int counted_range(Python *p, Tree *n, unsigned id) {
  Tree *iter = field(n, "iter");
  if (!is(n, "For") || !range_call(p, iter)) {
    return 0;
  }
  Tree *args = field(iter, "args");
  int arity = range_arity(args);
  if (arity) {
    range_loop(p, args, arity, id, 0);
    return 1;
  }
  emit(p, "const $r%u=", id);
  expr(p, iter);
  emit(p, ";const $stop%u=$r%u.stop,$step%u=$r%u.step;", id, id, id, id);
  emit(p,
       "for(let "
       "$tmp%u=$r%u.start;$step%u>0?$tmp%u<$stop%u:$tmp%u>$stop%u;$tmp%u+=$step%u){",
       id, id, id, id, id, id, id, id, id);
  return 1;
}

static void loop_statement(Python *p, Tree *n, unsigned id) {
  unsigned saved = p->loop;
  p->loop = id;
  emit(p, "let $broke%u=false;", id);
  if (is(n, "While")) {
    emit(p, "while($bool(");
    expr(p, field(n, "test"));
    emit(p, ")){");
  } else {
    if (is(n, "AsyncFor")) {
      emit(p, "const $ait%u=", id);
      expr(p, field(n, "iter"));
      emit(p,
           ".__aiter__();while(true){let $tmp%u;try{$tmp%u=await "
           "$ait%u.__anext__();}catch($err){if($err.kind==='StopAsyncIteration')break;"
           "throw $err;}",
           id, id, id);
    } else if (!counted_range(p, n, id)) {
      emit(p, "for(const $tmp%u of $iter(", id);
      expr(p, field(n, "iter"));
      emit(p, ")){");
    }
    assign(p, field(n, "target"), id);
  }
  block(p, field(n, "body"));
  emit(p, "}");
  p->loop = saved;
  if (field(n, "orelse")) {
    emit(p, "if(!$broke%u){", id);
    block(p, field(n, "orelse"));
    emit(p, "}");
  }
}

static void class_def(Python *p, Tree *n) {
  const char *name = text(n, "name");
  Tree *base = field(n, "bases");
  Tree *option = field(n, "keywords");
  Tree *decorators = field(n, "decorator_list");
  if (more(base) || more(option) ||
      (option && strcmp(text(option, "arg"), "metaclass"))) {
    unsupported(p, n, "class options");
  }
  /* Evaluate decorator expressions in source order. Apply them inside out
   * after the metaclass has seen the complete class namespace. The setup
   * closure retains the actual class even if a decorator replaces its name. */
  for (Tree *dec = decorators; dec; dec = more(dec)) {
    emit(p, "const $decorator%zu=", dec->offset);
    expr(p, dec);
    emit(p, ";");
  }
  Tree *params = field(n, "type_params");
  ScopePy parameters = {0};
  if (params) {
    emit(p, "{");
    type_parameters(p, params, &parameters);
  }
  emit(p,
       "const "
       "$cls%zu=$v_%s=function(...$args){if($cls%zu.$construct)return "
       "$cls%zu.$construct(...$args);"
       "if($cls%zu.$checkAbstract)$cls%zu.$"
       "checkAbstract();const "
       "$self={$type:$cls%zu};$cls%zu.$setup($self,$args);if($self.__init__)$self.__"
       "init__(.."
       ".$"
       "args);return "
       "$self;};$v_%s.$setup=function($self,$initArgs){",
       n->offset, name, n->offset, n->offset, n->offset, n->offset, n->offset,
       n->offset, name);
  if (base) {
    emit(p, "$cls%zu.__base__.$setup($self,$initArgs);$self.$super%zu={...$self};",
         n->offset, n->offset);
  }
  for (Tree *v = field(n, "body"); v; v = more(v)) {
    if (function(v)) {
      int binding = method_binding(p, v);
      if (binding == PROPERTY_SET) {
        continue;
      }
      if (binding == PROPERTY_GET) {
        const char *key = text(v, "name");
        Tree *setter = NULL;
        for (Tree *next = more(v); next; next = more(next)) {
          if (function(next) && !strcmp(text(next, "name"), key) &&
              method_binding(p, next) == PROPERTY_SET) {
            setter = next;
            break;
          }
        }
        emit(p,
             "if($self.$type.%s && "
             "$self.$type.%s.$isProperty){Object.defineProperty($self,'%s',{"
             "configurable:"
             "true,get:$bindMethod($"
             "method%zu,$self),set:",
             key, key, key, v->offset);
        if (setter) {
          emit(p, "$bindMethod($method%zu,$self)", setter->offset);
        } else {
          emit(p, "undefined");
        }
        emit(p, "});}else{$self.%s=$self.$type.%s;}", key, key);
        continue;
      }
      if (binding != INSTANCE_METHOD) {
        emit(p, "$self.%s=$self.$type.%s;", text(v, "name"), text(v, "name"));
        continue;
      }
      emit(p, "$bindClassMember($cls%zu.$members.%s,$self,'%s');", n->offset,
           text(v, "name"), text(v, "name"));
    } else if (is(v, "AnnAssign") && is(field(v, "target"), "Name")) {
      if (field(v, "value")) {
        const char *key = text(field(v, "target"), "id");
        emit(p, "$bindClassMember($cls%zu.$members.%s,$self,'%s',true);", n->offset,
             key, key);
      }
    } else if (is(v, "Assign") && is(field(v, "targets"), "Name") &&
               !more(field(v, "targets"))) {
      const char *key = text(field(v, "targets"), "id");
      emit(p, "$bindClassMember($cls%zu.$members.%s,$self,'%s',true);", n->offset, key,
           key);
    } else if (!is(v, "Pass") &&
               !(is(v, "Expr") && is(field(v, "value"), "Constant"))) {
      unsupported(p, v, "class member");
    }
  }
  emit(p, "};$v_%s.__name__='%s';$v_%s.__module__=$moduleName;$v_%s.__base__=", name,
       name, name, name);
  if (params || is(base, "Subscript")) {
    emit(p, "$lib__typing.$generic($v_%s,", name);
    expr(p, base);
    emit(p, params ? ",$params)" : ",$tuple([]))");
  } else if (base) {
    expr(p, base);
  } else {
    emit(p, "$baseObject");
  }
  emit(p, ";$v_%s.$members={...$v_%s.__base__.$members};", name, name);
  if (!params && p->uses_type_params) {
    emit(p, "$v_%s.__type_params__=$tuple([]);", name);
  }
  /* A class assignment can read earlier entries of its own namespace.
   * Methods retain their enclosing lexical scope instead. */
  ScopePy members = {.parent = p->scope, .class_name = name};
  int annotations = p->uses_annotations;
  if (annotations) {
    emit(p, "$v_%s.__annotations__=new Map();", name);
  }
  for (Tree *v = field(n, "body"); v; v = more(v)) {
    if (function(v)) {
      const char *key = text(v, "name");
      int binding = method_binding(p, v);
      if (binding != STATIC_METHOD && binding != CLASS_METHOD) {
        /* Evaluate decorators, defaults and annotations once in class order.
         * Each instance binds the same function to a different receiver. */
        Tree *outer = p->derived_method;
        p->derived_method = base ? n : NULL;
        emit(p, "const $method%zu=", v->offset);
        define(p, v, binding);
        emit(p, ";");
        p->derived_method = outer;
        if (binding == INSTANCE_METHOD) {
          emit(p, "$v_%s.$members.%s={bind:false,value:$method%zu};", name, key,
               v->offset);
        } else if (binding == PROPERTY_GET) {
          emit(
              p,
              "$v_%s.$members.%s={bind:false,value:{$isProperty:true,fget:$method%zu,__"
              "isabstractmethod__:!!$method%zu.__isabstractmethod__}};",
              name, key, v->offset, v->offset);
        } else {
          emit(p,
               "$v_%s.$members.%s.value.fset=$method%zu;if($method%zu.__"
               "isabstractmethod__)$v_%s.$members.%s.value.__isabstractmethod__=true;",
               name, key, v->offset, v->offset, name, key);
        }
        continue;
      }
      emit(p, "$v_%s.$members.%s={bind:%s,value:", name, key,
           binding == CLASS_METHOD ? "true" : "false");
      define(p, v, binding);
      emit(p, "};");
    } else if (is(v, "Assign") || is(v, "AnnAssign")) {
      const char *key = text(field(v, is(v, "Assign") ? "targets" : "target"), "id");
      if (field(v, "value")) {
        emit(p, "$v_%s.$members.%s={bind:false,value:", name, key);
        p->scope = &members;
        expr(p, field(v, "value"));
        bind_name(p, key, 0);
        p->scope = members.parent;
        emit(p, "};");
      }
      if (is(v, "AnnAssign") && atoi(text(v, "simple"))) {
        if (!annotations) {
          emit(p, "$v_%s.__annotations__=new Map();", name);
        }
        annotations = 1;
        emit(p, "$v_%s.__annotations__.set('%s',", name, key);
        annotation(p, field(v, "annotation"));
        emit(p, ");");
      }
    }
  }
  emit(p, "$bindMembers($v_%s);", name);
  if (option) {
    emit(p, "const $meta%zu=", n->offset);
    expr(p, field(option, "value"));
    emit(p,
         ";if($meta%zu.$initialize)$meta%zu.$initialize($v_%s);else "
         "if($meta%zu!==$pythonType)throw $TypeError('unsupported Python metaclass');",
         n->offset, n->offset, name, n->offset);
  } else if (base) {
    emit(p,
         "if($v_%s.__base__.$type && "
         "$v_%s.__base__.$type.$initialize)$v_%s.__base__.$type.$initialize($v_%s);",
         name, name, name, name);
  }
  if (params) {
    p->scope = parameters.parent;
    emit(p, "}");
  }
  if (decorators) {
    emit(p, "$v_%s=", name);
    for (Tree *dec = decorators; dec; dec = more(dec)) {
      emit(p, "$decorator%zu(", dec->offset);
    }
    emit(p, "$v_%s", name);
    for (Tree *dec = decorators; dec; dec = more(dec)) {
      emit(p, ")");
    }
    emit(p, ";");
  }
}

static void with_statement(Python *p, Tree *n, Tree *item) {
  if (!item) {
    block(p, field(n, "body"));
    return;
  }
  unsigned id = ++p->serial;
  int async = is(n, "AsyncWith");
  const char *wait = async ? "await " : "";
  /* Resolve both methods before entering. An entry failure must not invoke
   * this manager's exit, and rebinding it in the body must have no effect. */
  emit(p, "{const $ctx%u=$contextMethods(", id);
  expr(p, field(item, "context_expr"));
  emit(p, ",%s);const $tmp%u=%s$ctx%u.enter();let $normal%u=true;try{",
       async ? "true" : "false", id, wait, id, id);
  if (field(item, "optional_vars")) {
    assign(p, field(item, "optional_vars"), id);
  }
  with_statement(p, n, more(item));
  emit(p,
       "}catch($withError%u){$normal%u=false;const $saved%u=$errors.handled;"
       "$errors.handled=$chain($withError%u);try{if(!$bool(%s$ctx%u.exit($pythonType($"
       "withError%u),"
       "$withError%u,$withError%u.__traceback__??null)))throw "
       "$withError%u;}catch($exitError%u){"
       "throw $chain($exitError%u);}finally{$errors.handled=$saved%u;}}"
       "finally{if($normal%u)%s$ctx%u.exit(null,null,null);}}",
       id, id, id, id, wait, id, id, id, id, id, id, id, id, id, wait, id);
}

/* The linked exception registry is shared by Python modules. Save its dynamic
 * handler state across nested calls and restore it on every control transfer.
 * Generator lowering lifts catch bindings into its frame, so each synthetic
 * binding needs a distinct name even when its source scopes do not overlap. */
static void try_statement(Python *p, Tree *n, unsigned id) {
  Tree *handlers = field(n, "handlers"), *final = field(n, "finalbody");
  int star = is(n, "TryStar");
  if (final) {
    emit(p, "{const $before%u=$errors.handled;try{", id);
  }
  if (handlers) {
    emit(p, "let $ok%u=false;try{", id);
  }
  block(p, field(n, "body"));
  if (handlers) {
    emit(p,
         "$ok%u=true;}catch($error%u){const $saved%u=$errors.handled;"
         "$errors.handled=$chain($error%u);try{",
         id, id, id, id);
    if (star) {
      emit(p, "let $pending=$error%u.exceptions||[$error%u];", id, id);
    }
    for (Tree *h = handlers; h; h = more(h)) {
      if (star) {
        emit(p, "{const $part=$pending.filter($e=>$matches($e,");
      } else {
        emit(p, "if($matches($error%u,", id);
      }
      expr(p, field(h, "type"));
      if (star) {
        emit(p,
             "));$pending=$pending.filter($e=>!$part.includes($e));if($part.length){"
             "$errors.handled=$ExceptionGroup($error%u.message,$part);",
             id);
      } else {
        emit(p, ")){");
      }
      if (field(h, "name")) {
        emit(p, "$v_%s=$errors.handled;", text(h, "name"));
      }
      block(p, field(h, "body"));
      emit(p, star ? "}}" : "}else ");
    }
    emit(p,
         star ? "if($pending.length)throw $ExceptionGroup($error%u.message,$pending);"
              : "throw $error%u;",
         id);
    emit(p,
         "}catch($handlerRaised%u){throw "
         "$chain($handlerRaised%u);}finally{$errors.handled=$saved%u;}}",
         id, id, id);
    if (field(n, "orelse")) {
      emit(p, "if($ok%u){", id);
      block(p, field(n, "orelse"));
      emit(p, "}");
    }
  }
  if (final) {
    emit(p,
         "}catch($escaping%u){$errors.handled=$chain($escaping%u);throw $escaping%u;}"
         "finally{try{",
         id, id, id);
    block(p, final);
    emit(p,
         "}catch($finalRaised%u){throw "
         "$chain($finalRaised%u);}finally{$errors.handled=$before%u;}}}",
         id, id, id);
  }
}

static void pattern(Python *p, Tree *n, const char *subject) {
  if (is(n, "MatchSingleton") || is(n, "MatchValue")) {
    emit(p, "$compare('==',%s,", subject);
    expr(p, is(n, "MatchSingleton") ? n : field(n, "value"));
    emit(p, ")");
  } else if (is(n, "MatchAs") || is(n, "MatchStar")) {
    emit(p, "(");
    if (field(n, "pattern")) {
      pattern(p, field(n, "pattern"), subject);
      emit(p, "&&");
    }
    if (field(n, "name")) {
      emit(p, "(($v_%s=%s),true)", text(n, "name"), subject);
    } else {
      emit(p, "true");
    }
    emit(p, ")");
  } else if (is(n, "MatchOr")) {
    emit(p, "(");
    for (Tree *a = field(n, "patterns"); a; a = more(a)) {
      pattern(p, a, subject);
      if (more(a)) {
        emit(p, "||");
      }
    }
    emit(p, ")");
  } else if (is(n, "MatchClass")) {
    Tree *parts = field(n, "patterns"), *keywords = field(n, "kwd_patterns");
    emit(p, "(($s)=>{const $values=$classPattern($s,");
    expr(p, field(n, "cls"));
    emit(p, ",%d,[", count(parts));
    for (Tree *attr = field(n, "kwd_attrs"); attr; attr = more(attr)) {
      emit(p, "'%s',", attr->text);
    }
    emit(p, "]);if(!$values)return false;");
    int index = 0;
    for (int group = 0; group < 2; group++) {
      for (Tree *v = group ? keywords : parts; v; v = more(v)) {
        emit(p, "{const $part=$values[%d];if(!", index++);
        pattern(p, v, "$part");
        emit(p, ")return false;}");
      }
    }
    emit(p, "return true;})(%s)", subject);
  } else if (is(n, "MatchSequence") || is(n, "MatchMapping")) {
    Tree *parts = field(n, "patterns"), *keys = field(n, "keys"),
         *rest = field(n, "rest");
    int total = count(parts), star = 0;
    for (Tree *v = parts; v; v = more(v)) {
      if (is(v, "MatchStar")) {
        star = 1;
      }
    }
    emit(p, "(($s)=>{");
    if (is(n, "MatchSequence")) {
      emit(p, "if(!Array.isArray($s)||$s.length%s%d)return false;",
           star ? "<" : "!==", total - star);
    }
    if (is(n, "MatchMapping")) {
      emit(p, "if(!($s instanceof Map))return false;");
      if (rest) {
        emit(p, "const $rest=$method($s,'copy');");
      }
    }
    int index = 0, after = 0;
    for (Tree *v = parts; v; v = more(v), index++) {
      emit(p, "{");
      if (keys) {
        emit(p, "const $k=");
        expr(p, keys);
        emit(p,
             ";const $missing={};const "
             "$part=$method($s,'get',$k,$missing);if($part===$missing)return false;");
        if (rest) {
          emit(p, "$remove($rest,$k);");
        }
        keys = more(keys);
      } else if (is(v, "MatchStar")) {
        emit(p, "const $part=$s.slice(%d,$s.length-%d);", index, total - index - 1);
        after = 1;
      } else if (after) {
        emit(p, "const $part=$s[$s.length-%d];", total - index);
      } else {
        emit(p, "const $part=$s[%d];", index);
      }
      emit(p, "if(!");
      pattern(p, v, "$part");
      emit(p, ")return false;}");
    }
    if (rest) {
      emit(p, "$v_%s=$rest;", text(n, "rest"));
    }
    emit(p, "return true;})(%s)", subject);
  } else {
    unsupported(p, n, "match pattern");
  }
}

static const char *stdlib_module(const char *module) {
  static const struct {
    const char *name, *file;
  } entries[] = {
      {"queue", "python-collections/queue.c"},
      {"_queue", "python-collections/simple_queue.c"},
      {"codecs", "python-codecs/codecs.c"},
      {"_codecs", "python-codecs/codecs.c"},
      {"encodings", "python-codecs/encodings.c"},
      {"contextvars", "python-contextvars/contextvars.c"},
      {"_contextvars", "python-contextvars/contextvars.c"},
      {"io", "python-io/io.c"},
      {"_io", "python-io/io.c"},
      {"_pyio", "python-io/pyio.c"},
      {"_stat", "python-pathlib/stat.c"},
      {"calendar", "python-datetime/calendar.c"},
      {"stat", "python-pathlib/stat.c"},
      {"html", "python-html/html.c"},
      {"_compat_pickle", "python/compat_pickle.c"},
      {"_opcode_metadata", "python/opcode_metadata.c"},
      {"_opcode", "python/opcode.c"},
      {"keyword", "python-keyword/keyword.c"},
      {"colorsys", "python-colorsys/colorsys.c"},
      {"fnmatch", "python-pathlib/fnmatch.c"},
      {"shlex", "python-shlex/shlex.c"},
      {"difflib", "python-difflib/difflib.c"},
      {"_string", "python-string/formatter.c"},
      {"_json", "python/json_strings.c"},
      {"textwrap", "python-string/textwrap.c"},
      {"genericpath", "python-pathlib/genericpath.c"},
      {"_bisect", "python-collections/bisect.c"},
      {"_collections", "python-collections/collections.c"},
      {"_csv", "python-csv/csv.c"},
      {"_datetime", "python-datetime/datetime.c"},
      {"_functools", "python-itertools/functools.c"},
      {"_heapq", "python-collections/heapq.c"},
      {"_operator", "python-itertools/operator.c"},
      {"_pydatetime", "python-datetime/datetime.c"},
      {"_random", "python-random/random.c"},
      {"_struct", "python-struct/struct.c"},
      {"operator", "python-itertools/operator.c"},
      {"csv", "python-csv/csv.c"},
      {"zlib", "python-compression/zlib.c"},
      {"gzip", "python-compression/gzip.c"},
      {"binascii", "python-binascii/binascii.c"},
      {"PIL", "pillow/pil.c"},
      {"yaml", "pyyaml/yaml.c"},
      {"re", "python-re/re.c"},
      {"pathlib", "python-pathlib/pathlib.c"},
      {"os.path", "python-pathlib/os_path.c"},
      {"posixpath", "python-pathlib/os_path.c"},
      {"collections", "python-collections/collections.c"},
      {"heapq", "python-collections/heapq.c"},
      {"bisect", "python-collections/bisect.c"},
      {"datetime", "python-datetime/datetime.c"},
      {"struct", "python-struct/struct.c"},
      {"base64", "python-binascii/base64.c"},
      {"random", "python-random/random.c"},
      {"statistics", "python-statistics/statistics.c"},
      {"requests", "requests/requests.c"},
      {"urllib.parse", "python-urllib/urllib_parse.c"},
      {"numpy", "numpy/numpy.c"},
      {"numpy.linalg", "numpy/numpy_linalg.c"},
      {"itertools", "python-itertools/itertools.c"},
      {"functools", "python-itertools/functools.c"},
      {"argparse", "python-argparse/argparse.c"},
      {"tkinter", "tkinter/tkinter.c"},
      {"tkinter.ttk", "tkinter/tkinter_ttk.c"},
      {"tkinter.messagebox", "tkinter/tkinter_messagebox.c"},
      {"hashlib", "python/hashlib.c"},
      {"_sha3", "python/sha3.c"},
      {"mimetypes", "python/mimetypes.c"},
      {"_blake2", "python/blake2.c"},
      {"hmac", "python/hmac.c"},
      {"secrets", "python-random/secrets.c"},
  };

  for (size_t i = 0; i < sizeof entries / sizeof *entries; i++) {
    if (!strcmp(module, entries[i].name)) {
      return entries[i].file;
    }
  }
  return NULL;
}

/* A local module may be a Python source or a portable C99 entry. Resolve
 * the suffix before linking, so an error in a Python file always belongs
 * to that file and cannot redirect the import to a different language. */
static const char *local_module_suffix(Python *p, const char *module) {
  const char *path = p->source->path;
  const char *slash = strrchr(path, '/');
  size_t prefix = slash ? (size_t)(slash + 1 - path) : 0;
  size_t length = strlen(module);
  char *candidate = source_alloc(p->arena, prefix + length + 4);
  memcpy(candidate, path, prefix);
  memcpy(candidate + prefix, module, length);
  char *suffix = candidate + prefix + length;
  HostFileInfo info;
  strcpy(suffix, ".py");
  if (!host_stat(candidate, 1, &info)) {
    return ".py";
  }
  strcpy(suffix, ".c");
  return !host_stat(candidate, 1, &info) && info.kind == HOST_FILE ? ".c" : ".py";
}

static void token_constants(Python *p, const char *const *names) {
  /* The order of exact operators is observable when iterating the dict. */
  static const struct {
    const char *op, *name;
  } exact[] = {
      {"!", "EXCLAMATION"},
      {"!=", "NOTEQUAL"},
      {"%", "PERCENT"},
      {"%=", "PERCENTEQUAL"},
      {"&", "AMPER"},
      {"&=", "AMPEREQUAL"},
      {"(", "LPAR"},
      {")", "RPAR"},
      {"*", "STAR"},
      {"**", "DOUBLESTAR"},
      {"**=", "DOUBLESTAREQUAL"},
      {"*=", "STAREQUAL"},
      {"+", "PLUS"},
      {"+=", "PLUSEQUAL"},
      {",", "COMMA"},
      {"-", "MINUS"},
      {"-=", "MINEQUAL"},
      {"->", "RARROW"},
      {".", "DOT"},
      {"...", "ELLIPSIS"},
      {"/", "SLASH"},
      {"//", "DOUBLESLASH"},
      {"//=", "DOUBLESLASHEQUAL"},
      {"/=", "SLASHEQUAL"},
      {":", "COLON"},
      {":=", "COLONEQUAL"},
      {";", "SEMI"},
      {"<", "LESS"},
      {"<<", "LEFTSHIFT"},
      {"<<=", "LEFTSHIFTEQUAL"},
      {"<=", "LESSEQUAL"},
      {"=", "EQUAL"},
      {"==", "EQEQUAL"},
      {">", "GREATER"},
      {">=", "GREATEREQUAL"},
      {">>", "RIGHTSHIFT"},
      {">>=", "RIGHTSHIFTEQUAL"},
      {"@", "AT"},
      {"@=", "ATEQUAL"},
      {"[", "LSQB"},
      {"]", "RSQB"},
      {"^", "CIRCUMFLEX"},
      {"^=", "CIRCUMFLEXEQUAL"},
      {"{", "LBRACE"},
      {"|", "VBAR"},
      {"|=", "VBAREQUAL"},
      {"}", "RBRACE"},
      {"~", "TILDE"},
  };

  int number = 0;
  while (*names && strcmp(*names, "ENDMARKER")) {
    names++;
  }
  for (; *names; names++, number++) {
    int code = !strcmp(*names, "NT_OFFSET") ? 256 : number;
    emit(p, "$lib_token.%s=%d;$lib_token.tok_name.set(%d,'%s');\n", *names, code, code,
         *names);
  }
  for (size_t i = 0; i < sizeof exact / sizeof *exact; i++) {
    emit(p, "$lib_token.EXACT_TOKEN_TYPES.set('%s',$lib_token.%s);\n", exact[i].op,
         exact[i].name);
  }
}

static void module_metadata(Python *p, const char *module, const char *const *names) {
  /* These modules export their public names implicitly, without __all__. */
  if (!strcmp(module, "errno")) {
    emit(p, "$lib_errno.__name__='errno';\n");
    for (size_t i = 0; i < sizeof errno_values / sizeof *errno_values; i++) {
      const char *name = names[i + 1];
      int value = errno_values[i];
      emit(p, "$lib_errno.%s=%d;$lib_errno.errorcode.set(%d,'%s');\n", name, value,
           value, name);
    }
    return;
  }
  if (!strcmp(module, "_elementtree") || !strcmp(module, "pyexpat") ||
      !strcmp(module, "_md5") || !strcmp(module, "_sha1") || !strcmp(module, "_sha2") ||
      !strcmp(module, "_hashlib") || !strcmp(module, "_sha3") ||
      !strcmp(module, "_blake2") || !strcmp(module, "hmac") ||
      !strcmp(module, "uuid") || !strcmp(module, "_tokenize") ||
      !strcmp(module, "_pickle") || !strcmp(module, "decimal") ||
      !strcmp(module, "_decimal") || !strcmp(module, "time") ||
      !strcmp(module, "_strptime") || !strcmp(module, "array") ||
      !strcmp(module, "cmath") || !strcmp(module, "nturl2path") ||
      !strcmp(module, "abc") || !strcmp(module, "ipaddress") ||
      !strcmp(module, "_abc") || !strcmp(module, "_py_abc") ||
      !strcmp(module, "_statistics") || !strcmp(module, "_typing") ||
      !strcmp(module, "_opcode") || !strcmp(module, "sys")) {
    emit(p, "$lib_%s.__name__='%s';\n", module, module);
    return;
  }
  const char *public_name =
      !strcmp(module, "_collections_abc") ? "collections.abc" : module;
  emit(p, "$lib_%s.__name__='%s';$lib_%s.__all__=[", module, public_name, module);
  for (size_t i = 0; names[i]; i++) {
    emit(p, "%s'%s'", i ? "," : "", names[i]);
  }
  emit(p, "];\n");
  if (!strcmp(module, "hashlib") || !strcmp(module, "configparser") ||
      !strcmp(module, "tomllib")) {
    emit(p, "$lib_%s.__all__.$tuple=true;\n", module);
  }
  if (!strcmp(module, "token")) {
    token_constants(p, names);
  }
}

/* Keep a single Python namespace per linked C library. All import forms
 * share the exported functions and the mutable public name list. */
static void link_library(Python *p, const char *module, const char *file,
                         const char *const *names) {
  for (Binding *b = p->libraries; b; b = b->next) {
    if (!strcmp(b->name, module)) {
      return;
    }
  }
  const char *root =
      p->compiler_root && *p->compiler_root ? p->compiler_root : getenv("ZIRAN_ROOT");
  if (!root || !*root) {
    source_error(p->source, 0, "Python stdlib import requires ZIRAN_ROOT: %s", module);
  }
  Binding *b = source_alloc(p->arena, sizeof *b);
  b->name = module;
  b->next = p->libraries;
  p->libraries = b;
  emit(p->imports, "import * as $c_%s from '%s/modules/%s';\n", module, root, file);
  emit(p->imports, "const $lib_%s={...$numericModule($c_%s)", module, module);
  if (!strcmp(module, "hashlib") || !strcmp(module, "hmac")) {
    emit(p->imports, ",new:$c_%s.create", module);
  }
  if (!strcmp(module, "colorsys")) {
    emit(p->imports, ",ONE_THIRD:1/3,ONE_SIXTH:1/6,TWO_THIRD:2/3");
  }
  emit(p->imports, "};\n");
  module_metadata(p->imports, module, names);
  if (!strcmp(module, "mimetypes")) {
    emit(p->imports, "$lib_mimetypes._attach($lib_mimetypes);\n");
  }
}

static void import_module(Python *p, Tree *n, unsigned id) {
  int from = is(n, "ImportFrom");
  for (Tree *a = field(n, "names"); a; a = more(a)) {
    const char *module = from ? text(n, "module") : text(a, "name");
    const char *asname = field(a, "asname") ? text(a, "asname") : NULL;
    const char *name = asname ? asname : text(a, "name");
    if (!strcmp(module, "__future__") && strcmp(name, "*")) {
      emit(p, "$v_%s=$future", name);
      if (from) {
        emit(p, ".%s", text(a, "name"));
      }
      emit(p, ";");
      continue;
    }
    if (!strcmp(module, "builtins") && strcmp(name, "*")) {
      emit(p, "$v_%s=$builtins", name);
      if (from) {
        emit(p, ".%s", text(a, "name"));
      }
      emit(p, ";");
      continue;
    }
    /* A bare dotted import binds its package. Aliases and from-imports
       select the requested submodule inside that same package object. */
    const char *dot = strchr(module, '.');
    if (!from && !asname && dot && strcmp(module, "collections.abc") &&
        library_exports(module)) {
      module = name = source_text(p->arena, module, (size_t)(dot - module));
    }
    /* CPython publishes _collections_abc as collections.abc. A dotted
       import without an alias binds the package itself. */
    if (!strcmp(module, "collections.abc")) {
      if (!from && !asname) {
        module = name = "collections";
      } else {
        module = "_collections_abc";
      }
    }
    const char *const *exports = library_exports(module);
    if (!strcmp(module, "dataclasses")) {
      link_library(p, "keyword", stdlib_module("keyword"), library_exports("keyword"));
    }
    const char *library = exports ? stdlib_module(module) : NULL;
    if (library) {
      link_library(p, module, library, exports);
      if (!strcmp(module, "collections")) {
        emit(p, "$lib__collections_abc.$attach($lib_collections);");
      }
    }
    if (exports && !strcmp(name, "*")) {
      for (size_t i = 0; exports[i]; i++) {
        emit(p, "$v_%s=$lib_%s.%s;", exports[i], module, exports[i]);
      }
      continue;
    }
    if ((exports || !strcmp(module, "json") || !strcmp(module, "string") ||
         !strcmp(module, "contextlib")) &&
        strcmp(name, "*")) {
      emit(p, "$v_%s=$lib_%s", name, module);
      if (from) {
        emit(p, ".%s", text(a, "name"));
      }
      emit(p, ";");
      continue;
    }
    const char *suffix = tk_module(module);
    if (suffix) {
      if (!strcmp(name, "*")) {
        const char *const *names = tk_names(suffix);
        if (!names) {
          unsupported(p, n, "wildcard Tk import");
        }
        for (size_t i = 0; names[i]; ++i) {
          emit(p, "$v_%s=$tkinter%s.%s;", names[i], suffix, names[i]);
        }
      } else {
        if (!from && !asname) {
          name = "tkinter";
        }
        emit(p, "$v_%s=$tkinter%s", name, from || asname ? suffix : "");
        if (from) {
          emit(p, ".%s", text(a, "name"));
        }
        emit(p, ";");
      }
      continue;
    }
    /* Importing a submodule from its package binds the module itself. */
    if (from && !strcmp(module, "os") && !strcmp(text(a, "name"), "path")) {
      module = "os.path";
    } else if (from && !strcmp(module, "urllib") && !strcmp(text(a, "name"), "parse")) {
      module = "urllib.parse";
    }
    int submodule = from && strcmp(module, text(n, "module"));
    const char *stdlib = stdlib_module(module);
    int package = from && !strncmp(module, "ziran.", 6);
    if (!strcmp(name, "*") || (!package && !stdlib && strchr(module, '.')) ||
        !*module || atoi(text(n, "level")) > 1) {
      unsupported(p, n, "import path");
    }
    if (!strcmp(module, "asyncio")) {
      if (!from) {
        p->asyncio = name;
      } else if (!strcmp(text(a, "name"), "run")) {
        p->run_async = name;
      }
    }
    if (!strcmp(module, "math") || !strcmp(module, "asyncio")) {
      emit(p, "$v_%s=$%s", name, module);
      if (from) {
        emit(p, ".%s", text(a, "name"));
      }
    } else {
      if (p->scope->parent) {
        unsupported(p, n, "function local module import");
      }
      if (stdlib) {
        const char *root = p->compiler_root && *p->compiler_root ? p->compiler_root
                                                                 : getenv("ZIRAN_ROOT");
        if (!root || !*root) {
          source_error(p->source, n->offset,
                       "Python stdlib import requires ZIRAN_ROOT: %s", module);
        }
        emit(p->imports, "import * as $module%u_native from '%s/modules/%s';\n", id,
             root, stdlib);
        emit(p->imports, "const $module%u=$numericModule($module%u_native);\n", id, id);
        const char *dot = !from && !asname ? strchr(module, '.') : NULL;
        if (dot) {
          emit(p, "$v_%.*s={...($v_%.*s||{}),%s:$module%u}", (int)(dot - module),
               module, (int)(dot - module), module, dot + 1, id);
        } else {
          emit(p, "$v_%s=$module%u", name, id);
          if (from && !submodule) {
            emit(p, ".%s", text(a, "name"));
          }
        }
      } else if (package) {
        char *path = source_text(p->arena, module, strlen(module));
        for (char *c = path; *c; c++) {
          if (*c == '.') {
            *c = '/';
          }
        }
        emit(p->imports, "import {%s as $export%u} from '%s';\n", text(a, "name"), id,
             path);
        emit(p, "$v_%s=$typedImport.member($export%u)", name, id);
      } else {
        const char *extension = local_module_suffix(p, module);
        int foreign = !strcmp(extension, ".c");
        emit(p->imports, "import * as $module%u from './%s%s';\n", id, module,
             extension);
        emit(p, "$v_%s=", name);
        if (foreign) {
          emit(p, from ? "$typedImport.member(" : "$typedImport.namespaceView(");
        }
        emit(p, "$module%u", id);
        if (from) {
          emit(p, ".%s", text(a, "name"));
        }
        if (foreign) {
          emit(p, ")");
        }
      }
    }
    emit(p, ";");
    id = ++p->serial;
  }
}

static void block(Python *p, Tree *body) {
  for (Tree *n = body; n; n = more(n)) {
    mark(p, n);
    unsigned id = ++p->serial;
    Tree *v = field(n, "value"), *t = field(n, "target");
    if (is(n, "Pass") || is(n, "Global") || is(n, "Nonlocal")) {
      continue;
    }
    if (is(n, "Expr")) {
      expr(p, v);
      emit(p, ";");
    } else if (is(n, "Assign") || is(n, "AnnAssign")) {
      if (v && !unpack_literal(p, t ? t : field(n, "targets"), v)) {
        emit(p, "const $tmp%u=", id);
        expr(p, v);
        emit(p, ";");
        for (Tree *a = t ? t : field(n, "targets"); a; a = more(a)) {
          assign(p, a, id);
        }
      }
      /* Function-local annotations are neither evaluated nor published. */
      if (!p->scope->parent && is(n, "AnnAssign") && atoi(text(n, "simple"))) {
        emit(p, "$v___annotations__.set('%s',", text(t, "id"));
        annotation(p, field(n, "annotation"));
        emit(p, ");");
      }
    } else if (is(n, "AugAssign")) {
      const char *op = operator_name(p, field(n, "op"));
      const char *apply = !strcmp(op, "+") || !strcmp(op, "*") || !strcmp(op, "|")
                              ? "$inplace"
                              : "$binary";
      if (is(t, "Subscript")) {
        emit(p, "{const $obj=");
        expr(p, field(t, "value"));
        emit(p, ",$key=");
        expr(p, field(t, "slice"));
        emit(p, ";$put($obj,$key,%s('%s',$get($obj,$key),", apply, op);
        expr(p, v);
        emit(p, "));}");
      } else if (is(t, "Attribute")) {
        emit(p, "{const $obj=");
        expr(p, field(t, "value"));
        emit(p, ";$writeAttr($obj,'%s',%s('%s',$obj.%s,", text(t, "attr"), apply, op,
             text(t, "attr"));
        expr(p, v);
        emit(p, "));}");
      } else {
        target(p, t);
        emit(p, "=%s('%s',", apply, op);
        target(p, t);
        emit(p, ",");
        expr(p, v);
        emit(p, ");");
      }
    } else if (is(n, "Delete")) {
      for (Tree *a = field(n, "targets"); a; a = more(a)) {
        if (is(a, "Subscript")) {
          Tree *key = field(a, "slice");
          emit(p, is(key, "Slice") ? "$deleteSlice(" : "$remove(");
          expr(p, field(a, "value"));
          emit(p, ",");
          if (is(key, "Slice")) {
            expr(p, field(key, "lower"));
            emit(p, ",");
            expr(p, field(key, "upper"));
            emit(p, ",");
            expr(p, field(key, "step"));
          } else {
            expr(p, key);
          }
          emit(p, ");");
        } else if (is(a, "Name")) {
          target(p, a);
          emit(p, "=undefined;");
          publish_name(p, text(a, "id"));
        } else {
          emit(p, "$deleteAttr(");
          expr(p, field(a, "value"));
          emit(p, ",'%s');", text(a, "attr"));
        }
      }
    } else if (is(n, "If")) {
      emit(p, "if($bool(");
      expr(p, field(n, "test"));
      emit(p, ")){");
      block(p, field(n, "body"));
      emit(p, "}else{");
      block(p, field(n, "orelse"));
      emit(p, "}");
    } else if (is(n, "For") || is(n, "While") || is(n, "AsyncFor")) {
      loop_statement(p, n, id);
    } else if (is(n, "Break")) {
      emit(p, "$broke%u=true;break;", p->loop);
    } else if (is(n, "Continue")) {
      emit(p, "continue;");
    } else if (is(n, "Return")) {
      emit(p, "return ");
      expr(p, v);
      emit(p, ";");
    } else if (function(n)) {
      emit(p, "$v_%s=", text(n, "name"));
      define(p, n, 0);
      emit(p, ";");
      publish_name(p, text(n, "name"));
    } else if (is(n, "ClassDef")) {
      class_def(p, n);
      publish_name(p, text(n, "name"));
    } else if (is(n, "Assert")) {
      emit(p, "if(!$bool(");
      expr(p, field(n, "test"));
      emit(p, "))throw $AssertionError(");
      expr(p, field(n, "msg"));
      emit(p, ");");
    } else if (is(n, "Raise")) {
      if (!field(n, "exc")) {
        emit(p, "throw $reraise();");
      } else {
        emit(p, "throw $exception(");
        expr(p, field(n, "exc"));
        if (field(n, "cause")) {
          emit(p, ",");
          expr(p, field(n, "cause"));
        }
        emit(p, ");");
      }
    } else if (is(n, "Try") || is(n, "TryStar")) {
      try_statement(p, n, id);
    } else if (is(n, "With") || is(n, "AsyncWith")) {
      with_statement(p, n, field(n, "items"));
    } else if (is(n, "Import") || is(n, "ImportFrom")) {
      import_module(p, n, id);
      if (p->uses_namespace) {
        emit(p, "$globals();");
      }
    } else if (is(n, "TypeAlias")) {
      Tree *alias = field(n, "name");
      Tree *params = field(n, "type_params");
      ScopePy parameters = {0};
      target(p, alias);
      emit(p, "=(()=>{");
      type_parameters(p, params, &parameters);
      emit(p, "return $lib__typing.$alias('%s',$params,()=>", text(alias, "id"));
      lazy_type_expression(p, v);
      emit(p, ");})();");
      p->scope = parameters.parent;
      publish_name(p, text(alias, "id"));
    } else if (is(n, "Match")) {
      emit(p, "{const $subject=");
      expr(p, field(n, "subject"));
      emit(p, ";");
      for (Tree *c = field(n, "cases"); c; c = more(c)) {
        emit(p, "if(");
        pattern(p, field(c, "pattern"), "$subject");
        if (field(c, "guard")) {
          emit(p, "&&$bool(");
          expr(p, field(c, "guard"));
          emit(p, ")");
        }
        emit(p, "){");
        block(p, field(c, "body"));
        emit(p, "}else ");
      }
      emit(p, "{}}");
    } else {
      unsupported(p, n, "statement");
    }
    emit(p, "\n");
  }
}

/* Include just the language operations referenced by the module, and their
 * transitive dependencies. User names have a separate $v_ prefix. */
static void require_intrinsics(const char *code, unsigned char *used) {
  /* Generated helpers have ASCII identifiers. Match each whole name so
     $integer does not also pull in $int, or $order pull in $ord. */
  static const char identifier[] =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
  for (const char *name = strchr(code, '$'); name; name = strchr(name + 1, '$')) {
    size_t length = 1 + strspn(name + 1, identifier);
    for (size_t i = 0; i < sizeof intrinsics / sizeof *intrinsics; i++) {
      if (!used[i] && !strncmp(name, intrinsics[i].name, length) &&
          !intrinsics[i].name[length]) {
        used[i] = 1;
        require_intrinsics(intrinsics[i].body, used);
        break;
      }
    }
  }
}

/* A member access in a generated helper can wrap after the namespace.
 * Match the separator as well so a longer identifier is not a dependency. */
static int uses_namespace(const char *code, const char *name) {
  size_t length = strlen(name);
  while ((code = strstr(code, name))) {
    code += length;
    const char *next = code + strspn(code, " \t\r\n");
    if (*next == '.' || *next == '[') {
      return 1;
    }
  }
  return 0;
}

static size_t link_intrinsics(Python *p) {
  unsigned char used[sizeof intrinsics / sizeof *intrinsics] = {0};
  char *body = p->buffer;
  require_intrinsics(body, used);
  if (p->floats) {
    require_intrinsics("$floatBox", used);
  }
  require_intrinsics("$numericModule", used);
  if (p->uses_tk) {
    require_intrinsics(tk_source, used);
  }
  int slice = strstr(body, "$assignSlice(") || strstr(body, "$deleteSlice(");
  int extra = slice || strstr(body, "$py_") != NULL;
  int class_pattern = strstr(body, "$classPattern(") != NULL;
  if (extra) {
    require_intrinsics(extra_source, used);
  }
  if (slice) {
    require_intrinsics(slice_source, used);
  }
  p->buffer = NULL;
  p->capacity = 0;
  p->generated->length = 0;
  emit(p, "%s", p->imports->buffer);

  /* Link only the C99 libraries used by this image and its selected templates. */
  static const struct {
    const char *reference, *file;
  } dependencies[] = {{"$archivePaths", "python-pathlib/pathlib.c"},
                      {"$archiveZlib", "python-compression/zlib.c"},
                      {"$buffers", "python/buffers.c"},
                      {"$builtin_io", "python/builtin_io.c"},
                      {"$codecs", "python-codecs/codecs.c"},
                      {"$dates", "python-datetime/datetime.c"},
                      {"$descriptors", "python/descriptors.c"},
                      {"$dictionaryAPI", "python/dictionary.c"},
                      {"$errors", "python/exception_registry.c"},
                      {"$fiGzip", "python-compression/gzip.c"},
                      {"$fiIo", "python-io/io.c"},
                      {"$floatRepr", "python/floats.c"},
                      {"$hashAPI", "python/hashlib.c"},
                      {"$macAPI", "python/hmac.c"},
                      {"$randomAPI", "python-random/random.c"},
                      {"$json_strings", "python/json_strings.c"},
                      {"$pathOps", "python-pathlib/os_path.c"},
                      {"$xmlBase64", "python-binascii/base64.c"},
                      {"$patterns", "python-pathlib/fnmatch.c"},
                      {"$schedHeap", "python-collections/heapq.c"},
                      {"$sliceAPI", "python/slices.c"},
                      {"$stringAPI", "python/string_methods.c"},
                      {"$textCase", "text/casing.c"},
                      {"$typedImport", "python/typed_import.c"},
                      {"$binaryStruct", "python-struct/struct.c"},
                      {"$stats", "python-statistics/statistics.c"},
                      {"$system", "python/system.c"},
                      {"$urlparse", "python-urllib/urllib_parse.c"}};

  for (size_t d = 0; d < sizeof dependencies / sizeof *dependencies; d++) {
    const char *ref = dependencies[d].reference;
    int needed = uses_namespace(body, ref) ||
                 (extra && uses_namespace(extra_source, ref)) ||
                 (slice && uses_namespace(slice_source, ref)) ||
                 (p->uses_tk && uses_namespace(tk_source, ref));
    for (size_t i = 0; !needed && i < sizeof intrinsics / sizeof *intrinsics; i++) {
      needed = used[i] && uses_namespace(intrinsics[i].body, ref);
    }
    if (!needed) {
      continue;
    }
    const char *root =
        p->compiler_root && *p->compiler_root ? p->compiler_root : getenv("ZIRAN_ROOT");
    if (!root || !*root) {
      source_error(p->source, 0, "Python library imports require ZIRAN_ROOT");
    }
    if (!strcmp(ref, "$errors")) {
      emit(p, "import {registry as %s} from '%s/modules/%s';\n", ref, root,
           dependencies[d].file);
    } else {
      emit(p, "import * as %s_native from '%s/modules/%s';\n", ref, root,
           dependencies[d].file);
      emit(p, "const %s=$numericModule(%s_native);\n", ref, ref);
    }
  }
  for (size_t i = 0; i < sizeof intrinsics / sizeof *intrinsics; i++) {
    if (used[i]) {
      emit(p, "%s", intrinsics[i].body);
      const char *name = intrinsics[i].name;
      /* Only tag linked builtins. A class pattern must not pull in the
         buffer module merely to check whether a subject is a bytearray. */
      if (class_pattern) {
        static const char *const self_patterns[] = {
            "$bool", "$bytearray", "$bytes", "$dict", "$float", "$frozenset",
            "$int",  "$list",      "$set",   "$str",  "$tuple", NULL};
        for (int k = 0; self_patterns[k]; k++) {
          if (!strcmp(name, self_patterns[k])) {
            emit(p, "%s.$matchSelf=true;\n", name);
            break;
          }
        }
      }
      if (!strncmp(name, "$lib_", 5)) {
        const char *const *exports = library_exports(name + 5);
        if (exports) {
          module_metadata(p, name + 5, exports);
        }
      }
    }
  }
  if (extra) {
    emit(p, "%s", extra_source);
  }
  if (slice) {
    emit(p, "%s", slice_source);
  }
  if (p->uses_tk) {
    emit(p, "%s", tk_source);
  }
  for (FloatConstant *constant = p->floats; constant; constant = constant->next) {
    emit(p, "const $floatConst%u=$floatBox(%s%s);\n", constant->id,
         constant->negative ? "-" : "", constant->text);
  }
  for (SourcePosition *pos = p->arena->positions; pos && pos->generated == p->generated;
       pos = pos->previous) {
    pos->offset += p->generated->length;
  }
  size_t prefix = p->generated->length;
  emit(p, "%s", body);
  return prefix;
}

Node *python_parse(const char *compiler_root, Source *source, int entry) {
  ScopePy module = {0};
  Python state = {.arena = source->arena,
                  .source = source,
                  .scope = &module,
                  .compiler_root = compiler_root,
                  .generated = source_alloc(source->arena, sizeof(Source))};
  Python *p = &state;
  *p->generated = (Source){source->path, NULL, 0, p->arena};
  Tree *body = field(parse_tree(p), "body");
  Source prefix = {0};
  Python imports = {.generated = &prefix, .source = source, .arena = p->arena};
  p->imports = &imports;
  emit(&imports, "import {print as $line,native as $native} from 'ziran';\n");
  const char *base = strrchr(source->path, '/');
  base = base ? base + 1 : source->path;
  if (entry) {
    emit(p, "const $moduleName='__main__';\n");
  } else {
    for (const char *c = base; *c; c++) {
      if (*c == '\'' || *c == '\\' || *c == '\n' || *c == '\r') {
        source_error(source, 0, "invalid Python module path");
      }
    }
    emit(p, "const $moduleName='%.*s';\n", (int)strlen(base) - 3, base);
  }

  declarations(p, body);
  if (p->module_annotations) {
    emit(p, "$v___annotations__=new Map();\n");
  }
  if (p->uses_builtins) {
    builtins_module(p);
  }
  if (p->uses_namespace) {
    global_names(p, &module);
  }
  if (entry) {
    emit(p, "export %sfunction main(){\ntry{\n", p->async_entry ? "async " : "");
  }
  block(p, body);
  if (entry) {
    emit(p, "}catch($thrown){$uncaught($thrown);}\n}\n");
  } else {
    for (Binding *b = module.bindings; b; b = b->next) {
      emit(p, "export {$v_%s as %s};\n", b->name, b->name);
    }
  }
  size_t helpers = link_intrinsics(p);
  p->generated->text = p->buffer;
  Node *root = source_parse(p->generated, 0);
  if (root) {
    python_selectors(root, "$method", "name", 1);
    python_selectors(root, "$compare", "op", 0);
    python_selectors(root, "$binary", "op", 0);
    python_prune_helpers(root, helpers);
  }
  return root;
}
