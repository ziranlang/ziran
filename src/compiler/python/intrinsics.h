#include "library.h"

static const char *const builtins[] = {"print",
                                       "len",
                                       "str",
                                       "bool",
                                       "complex",
                                       "frozenset",
                                       "int",
                                       "float",
                                       "range",
                                       "list",
                                       "set",
                                       "dict",
                                       "tuple",
                                       "sum",
                                       "min",
                                       "max",
                                       "abs",
                                       "round",
                                       "sorted",
                                       "reversed",
                                       "enumerate",
                                       "zip",
                                       "any",
                                       "all",
                                       "map",
                                       "filter",
                                       "repr",
                                       "next",
                                       "iter",
                                       "chr",
                                       "ord",
                                       "pow",
                                       "divmod",
                                       "isinstance",
                                       "Exception",
                                       "ValueError",
                                       "ExceptionGroup",
                                       "TypeError",
                                       "IndexError",
                                       "KeyError",
                                       "AssertionError",
                                       "RuntimeError",
                                       "ZeroDivisionError",
                                       "StopAsyncIteration",
                                       "StopIteration"};

/* These compiler templates use the same intermediate syntax as Java.
 * Each selected body is lowered into ordinary ZX functions. */
static const struct {
  const char *name, *body;
} intrinsics[] = {
    {"$complex", complex_source},
    {"$frozenset", frozen_source},
    {"$lib_json", json_source},
    {"$lib_string", string_source},
    {"$error", "function $error(kind) {\n"
               "  const make = (message = \"\") => ({ kind, message });\n"
               "  make.kind = kind;\n"
               "  return make;\n"
               "}\n"},
    {"$Exception", "const $Exception = $error(\"Exception\");\n"},
    {"$ValueError", "const $ValueError = $error(\"ValueError\");\n"},
    {"$TypeError", "const $TypeError = $error(\"TypeError\");\n"},
    {"$AssertionError", "const $AssertionError = $error(\"AssertionError\");\n"},
    {"$RuntimeError", "const $RuntimeError = $error(\"RuntimeError\");\n"},
    {"$KeyError", "const $KeyError = $error(\"KeyError\");\n"},
    {"$IndexError", "const $IndexError = $error(\"IndexError\");\n"},
    {"$StopIteration", "const $StopIteration = $error(\"StopIteration\");\n"},
    {"$StopAsyncIteration",
     "const $StopAsyncIteration = $error(\"StopAsyncIteration\");\n"},
    {"$ZeroDivisionError",
     "const $ZeroDivisionError = $error(\"ZeroDivisionError\");\n"},
    {"$ExceptionGroup", "function $ExceptionGroup(message, exceptions) {\n"
                        "  return { kind: \"ExceptionGroup\", message, exceptions };\n"
                        "}\n"},
    {"$exception", "function $exception(e) {\n"
                   "  return typeof e === \"function\" ? e() : e;\n"
                   "}\n"},
    {"$matches", "function $matches(e, t) {\n"
                 "  if (Array.isArray(t)) return t.some((x) => $matches(e, x));\n"
                 "  return t === null || t === $Exception || e.kind === t.kind;\n"
                 "}\n"},
    {"$bind",
     "function $bind(args, names, posOnly, positional, defaults, rest, kw) {\n"
     "  const last = args[args.length - 1];\n"
     "  const keys = last && last.$keywords ? args.pop().$keywords : {};\n"
     "  const result = [];\n"
     "  if (!rest && args.length > positional)\n"
     "    throw $TypeError(\"too many positional arguments\");\n"
     "  for (let i = 0; i < names.length; i++) {\n"
     "    const name = names[i];\n"
     "    let value = i < positional && i < args.length ? args[i] : undefined;\n"
     "    if (i >= posOnly && Object.hasOwn(keys, name)) {\n"
     "      if (value !== undefined) throw $TypeError(\"multiple values for \" + "
     "name);\n"
     "      value = keys[name];\n"
     "      delete keys[name];\n"
     "    }\n"
     "    if (value === undefined) value = defaults[i];\n"
     "    if (value === undefined) throw $TypeError(\"missing argument \" + name);\n"
     "    result.push(value);\n"
     "  }\n"
     "  if (rest) result.rest = $tuple(args.slice(positional));\n"
     "  if (kw) result.kw = new Map(Object.entries(keys));\n"
     "  else if (Object.keys(keys).length) throw $TypeError(\"unexpected keyword\");\n"
     "  return result;\n"
     "}\n"},
    {"$object", "function $object(x) {\n"
                "  return Object.fromEntries(x);\n"
                "}\n"},
    {"$tuple", "function $tuple(x = []) {\n"
               "  const a = Array.from($iter(x));\n"
               "  a.$tuple = true;\n"
               "  return a;\n"
               "}\n"},
    {"$iter", "function $iter(x) {\n"
              "  if (x != null && x.__iter__) return $iter(x.__iter__());\n"
              "  return x instanceof Map ? x.keys() : x;\n"
              "}\n"},
    {"$iterator", "function $iterator(x) {\n"
                  "  return $iter(x)[Symbol.iterator]();\n"
                  "}\n"},
    {"$coroutine",
     "function $coroutine(start) {\n"
     "  let used = false;\n"
     "  return {\n"
     "    then(resolve, reject) {\n"
     "      if (used) {\n"
     "        reject($RuntimeError(\"cannot reuse already awaited coroutine\"));\n"
     "        return;\n"
     "      }\n"
     "      used = true;\n"
     "      start().then(resolve, reject);\n"
     "    }\n"
     "  };\n"
     "}\n"},
    {"$list", "function $list(x = []) {\n"
              "  return Array.from($iter(x));\n"
              "}\n"},
    {"$set", "function $set(x = []) {\n"
             "  return new Set($iter(x));\n"
             "}\n"},
    {"$dict",
     "function $dict(x = []) {\n"
     "  return x.$keywords ? new Map(Object.entries(x.$keywords)) : new Map(x);\n"
     "}\n"},
    {"$len", "function $len(x) {\n"
             "  if (typeof x === \"string\") return Array.from(x).length;\n"
             "  if (x instanceof Map || x instanceof Set) return x.size;\n"
             "  if (x.__len__) return x.__len__();\n"
             "  return x.length;\n"
             "}\n"},
    {"$bool",
     "function $bool(x) {\n"
     "  if (!x) return false;\n"
     "  if (x.__bool__) return x.__bool__();\n"
     "  if (Array.isArray(x) || x instanceof Set || x instanceof Map || x.__len__)\n"
     "    return $len(x) !== 0;\n"
     "  return true;\n"
     "}\n"},
    {"$str", "function $str(x = \"\") {\n"
             "  if (x === null) return \"None\";\n"
             "  if (x === true) return \"True\";\n"
             "  if (x === false) return \"False\";\n"
             "  if (Array.isArray(x)) {\n"
             "    const body = x.map((v) => $repr(v)).join(\", \");\n"
             "    return x.$tuple ? \"(\" + body + (x.length === 1 ? \",\" : \"\") + "
             "\")\" : \"[\" + body + \"]\";\n"
             "  }\n"
             "  if (x instanceof Map) {\n"
             "    const items = [];\n"
             "    for (const pair of x.entries()) items.push($repr(pair[0]) + \": \" + "
             "$repr(pair[1]));\n"
             "    return \"{\" + items.join(\", \") + \"}\";\n"
             "  }\n"
             "  if (x instanceof Set)\n"
             "    return x.size\n"
             "      ? \"{\" +\n"
             "          Array.from(x)\n"
             "            .map((v) => $repr(v))\n"
             "            .join(\", \") +\n"
             "          \"}\"\n"
             "      : \"set()\";\n"
             "  if (x.__str__) return x.__str__();\n"
             "  if (x.kind && x.message !== undefined) return String(x.message);\n"
             "  return String(x);\n"
             "}\n"},
    {"$repr", "function $repr(x) {\n"
              "  if (typeof x !== \"string\") return $str(x);\n"
              "  const quote = x.includes(\"'\") && !x.includes('\"') ? '\"' : \"'\";\n"
              "  return (\n"
              "    quote +\n"
              "    x\n"
              "      .replaceAll(\"\\\\\", \"\\\\\\\\\")\n"
              "      .replaceAll(quote, \"\\\\\" + quote)\n"
              "      .replaceAll(\"\\n\", \"\\\\n\")\n"
              "      .replaceAll(\"\\t\", \"\\\\t\")\n"
              "      .replaceAll(\"\\r\", \"\\\\r\") +\n"
              "    quote\n"
              "  );\n"
              "}\n"},
    {"$print", "function $print(...args) {\n"
               "  const last = args[args.length - 1];\n"
               "  const options = last && last.$keywords ? args.pop().$keywords : {};\n"
               "  if (options.end !== undefined && options.end !== \"\\n\")\n"
               "    throw $ValueError(\"print requires newline ending\");\n"
               "  $line(args.map((x) => $str(x)).join(options.sep === undefined ? \" "
               "\" : options.sep));\n"
               "  return null;\n"
               "}\n"},
    {"$format", "function $format(x, conversion, spec) {\n"
                "  if (!spec) return conversion === 114 ? $repr(x) : $str(x);\n"
                "  if (spec.endsWith(\"f\") && spec.startsWith(\".\"))\n"
                "    return x.toFixed(Number(spec.slice(1, -1)));\n"
                "  if (spec.endsWith(\"d\"))\n"
                "    return $str(x).padStart(\n"
                "      Number(spec.slice(0, -1)),\n"
                "      spec.startsWith(\"0\") ? \"0\" : \" \"\n"
                "    );\n"
                "  throw $ValueError(\"unsupported format \" + spec);\n"
                "}\n"},
    {"$range", "function $range(a, b, step = 1) {\n"
               "  if (b === undefined) {\n"
               "    b = a;\n"
               "    a = 0;\n"
               "  }\n"
               "  if (step === 0) throw $ValueError(\"zero step\");\n"
               "  const length = Math.max(0, Math.ceil((b - a) / step));\n"
               "  return {\n"
               "    length,\n"
               "    start: a,\n"
               "    stop: b,\n"
               "    step,\n"
               "    __len__: () => length,\n"
               "    __getitem__: (i) => a + step * $index({ length }, i),\n"
               "    __str__: () => \"range(\" + a + \", \" + b + (step === 1 ? \"\" : "
               "\", \" + step) + \")\",\n"
               "    *[Symbol.iterator]() {\n"
               "      for (let i = a; step > 0 ? i < b : i > b; i += step) yield i;\n"
               "    }\n"
               "  };\n"
               "}\n"},
    {"$index", "function $index(a, i) {\n"
               "  if (i < 0) i += a.length;\n"
               "  if (!Number.isInteger(i) || i < 0 || i >= a.length)\n"
               "    throw $IndexError(\"index out of range\");\n"
               "  return i;\n"
               "}\n"},
    {"$get", "function $get(a, i) {\n"
             "  if (a instanceof Map) {\n"
             "    if (!a.has(i)) throw $KeyError(i);\n"
             "    return a.get(i);\n"
             "  }\n"
             "  if (typeof a === \"string\") a = Array.from(a);\n"
             "  if (a.__getitem__) return a.__getitem__(i);\n"
             "  return a[$index(a, i)];\n"
             "}\n"},
    {"$put", "function $put(a, i, v) {\n"
             "  if (a instanceof Map) a.set(i, v);\n"
             "  else if (a != null && a.__setitem__) a.__setitem__(i, v);\n"
             "  else if (Array.isArray(a) && !a.$tuple) a[$index(a, i)] = v;\n"
             "  else throw $TypeError(\"immutable value\");\n"
             "}\n"},
    {"$remove", "function $remove(a, i) {\n"
                "  if (a instanceof Map) {\n"
                "    if (!a.delete(i)) throw $KeyError(i);\n"
                "  } else a.splice($index(a, i), 1);\n"
                "}\n"},
    {"$slice",
     "function $slice(a, lo, hi, step) {\n"
     "  if (step === null) step = 1;\n"
     "  if (!step) throw $ValueError(\"zero slice step\");\n"
     "  const data = typeof a === \"string\" ? Array.from(a) : a;\n"
     "  const n = data.length,\n"
     "    low = step < 0 ? -1 : 0,\n"
     "    high = step < 0 ? n - 1 : n;\n"
     "  const clamp = (i) => Math.max(low, Math.min(high, i < 0 ? i + n : i));\n"
     "  const start = lo === null ? (step < 0 ? high : low) : clamp(lo);\n"
     "  const end = hi === null ? (step < 0 ? low : high) : clamp(hi);\n"
     "  const out = [];\n"
     "  for (let i = start; step > 0 ? i < end : i > end; i += step) "
     "out.push(data[i]);\n"
     "  return typeof a === \"string\" ? out.join(\"\") : a.$tuple ? $tuple(out) : "
     "out;\n"
     "}\n"},
    {"$integer",
     "function $integer(op, a, b) {\n"
     "  let value;\n"
     "  if (op === \"+\") value = a + b;\n"
     "  else if (op === \"-\") value = a - b;\n"
     "  else if (op === \"*\") value = a * b;\n"
     "  else if (op === \"**\") value = b < 0n ? Number(a) ** Number(b) : a ** b;\n"
     "  else if (op === \"|\") value = a | b;\n"
     "  else if (op === \"&\") value = a & b;\n"
     "  else if (op === \"^\") value = a ^ b;\n"
     "  else if (op === \"<<\" || op === \">>\") {\n"
     "    if (b < 0n) throw $ValueError(\"negative shift count\");\n"
     "    value = op === \"<<\" ? a << b : a >> b;\n"
     "  } else {\n"
     "    if (b === 0n) throw $ZeroDivisionError(\"division by zero\");\n"
     "    if (op === \"/\") return Number(a) / Number(b);\n"
     "    const q = a / b - (a % b !== 0n && a < 0n !== b < 0n ? 1n : 0n);\n"
     "    value = op === \"//\" ? q : a - q * b;\n"
     "  }\n"
     "  return Number.isSafeInteger(Number(value)) ? Number(value) : value;\n"
     "}\n"},
    {"$binary",
     "function $binary(op, a, b) {\n"
     "  if (typeof a === \"number\" && typeof b === \"number\") {\n"
     "    if (op === \"+\" || op === \"-\" || op === \"*\") {\n"
     "      const value = op === \"+\" ? a + b : op === \"-\" ? a - b : a * b;\n"
     "      if (value >= -9007199254740991 && value <= 9007199254740991) return "
     "value;\n"
     "    } else if (b !== 0) {\n"
     "      if (op === \"%\") return a - Math.floor(a / b) * b;\n"
     "      if (op === \"/\") return a / b;\n"
     "      if (op === \"//\") return Math.floor(a / b);\n"
     "    }\n"
     "  }\n"
     "  return $binaryGeneral(op, a, b);\n"
     "}\n"
     "function $binaryGeneral(op, a, b) {\n"
     "  if (\n"
     "    (typeof a === \"bigint\" || Number.isInteger(a)) &&\n"
     "    (typeof b === \"bigint\" || Number.isInteger(b))\n"
     "  ) {\n"
     "    if (\n"
     "      typeof a === \"bigint\" ||\n"
     "      typeof b === \"bigint\" ||\n"
     "      op === \"<<\" ||\n"
     "      op === \">>\" ||\n"
     "      op === \"&\" ||\n"
     "      op === \"|\" ||\n"
     "      op === \"^\" ||\n"
     "      (op === \"**\" && b >= 0) ||\n"
     "      (op === \"*\" && !Number.isSafeInteger(a * b)) ||\n"
     "      (op === \"+\" && !Number.isSafeInteger(a + b)) ||\n"
     "      (op === \"-\" && !Number.isSafeInteger(a - b))\n"
     "    ) {\n"
     "      return $integer(op, BigInt(a), BigInt(b));\n"
     "    }\n"
     "  }\n"
     "  if (op === \"+\") {\n"
     "    if (Array.isArray(a) && Array.isArray(b))\n"
     "      return a.$tuple ? $tuple(a.concat(b)) : a.concat(b);\n"
     "    if (a != null && a.__add__) return a.__add__(b);\n"
     "    if (b != null && b.__radd__) return b.__radd__(a);\n"
     "    if (typeof a === \"string\" && typeof b === \"string\") return a + b;\n"
     "    if (typeof a === \"string\" || typeof b === \"string\" || a === null || b "
     "=== null)\n"
     "      throw $TypeError(\"invalid addition\");\n"
     "    return a + b;\n"
     "  }\n"
     "  if (op === \"-\") {\n"
     "    if (a != null && a.__sub__) return a.__sub__(b);\n"
     "    if (b != null && b.__rsub__) return b.__rsub__(a);\n"
     "    return a - b;\n"
     "  }\n"
     "  if (op === \"@\") return a.__matmul__(b);\n"
     "  if (op === \"*\") {\n"
     "    if (a != null && a.__mul__) return a.__mul__(b);\n"
     "    if (b != null && b.__rmul__) return b.__rmul__(a);\n"
     "    if (typeof b === \"string\" || Array.isArray(b)) {\n"
     "      if (!Number.isInteger(a)) throw $TypeError(\"invalid repetition\");\n"
     "      return $binary(\"*\", b, a);\n"
     "    }\n"
     "    if ((typeof a === \"string\" || Array.isArray(a)) && !Number.isInteger(b))\n"
     "      throw $TypeError(\"invalid repetition\");\n"
     "    if (typeof a === \"string\") return a.repeat(Math.max(0, b));\n"
     "    if (Array.isArray(a)) {\n"
     "      const out = [];\n"
     "      for (let i = 0; i < b; i++) out.push(...a);\n"
     "      return a.$tuple ? $tuple(out) : out;\n"
     "    }\n"
     "    return a * b;\n"
     "  }\n"
     "  if (op === \"**\") return a ** b;\n"
     "  if (typeof a === \"boolean\" && typeof b === \"boolean\") {\n"
     "    if (op === \"&\") return a && b;\n"
     "    if (op === \"|\") return a || b;\n"
     "    if (op === \"^\") return a !== b;\n"
     "  }\n"
     "  if (op === \"<<\") return a << b;\n"
     "  if (op === \">>\") return a >> b;\n"
     "  if (op === \"&\") return a != null && a.__and__ ? a.__and__(b) : a & b;\n"
     "  if (op === \"|\") return a != null && a.__or__ ? a.__or__(b) : a | b;\n"
     "  if (op === \"^\") return a != null && a.__xor__ ? a.__xor__(b) : a ^ b;\n"
     "  if (op === \"/\" && a != null && a.__truediv__) return a.__truediv__(b);\n"
     "  if (op === \"/\" && b != null && b.__rtruediv__) return b.__rtruediv__(a);\n"
     "  if (b === 0) throw $ZeroDivisionError(\"division by zero\");\n"
     "  if (op === \"/\") return a / b;\n"
     "  if (op === \"//\") return Math.floor(a / b);\n"
     "  return a - Math.floor(a / b) * b;\n"
     "}\n"},
    {"$compare",
     "function $compare(op, a, b) {\n"
     "  if (op === \"is\") return a === b;\n"
     "  if (op === \"is not\") return a !== b;\n"
     "  if (op === \"not in\") return !$compare(\"in\", a, b);\n"
     "  if (op === \"in\") {\n"
     "    if (b instanceof Map || b instanceof Set) return b.has(a);\n"
     "    if (typeof b === \"string\") return b.includes(a);\n"
     "    for (const v of $iter(b)) if ($compare(\"==\", v, a)) return true;\n"
     "    return false;\n"
     "  }\n"
     "  if (op === \"<\") return a < b;\n"
     "  if (op === \">\") return a > b;\n"
     "  if (op === \"<=\") return a <= b;\n"
     "  if (op === \">=\") return a >= b;\n"
     "  if (op === \"!=\") return !$compare(\"==\", a, b);\n"
     "  if (a === b) return true;\n"
     "  if (Array.isArray(a) && Array.isArray(b))\n"
     "    return (\n"
     "      a.$tuple === b.$tuple &&\n"
     "      a.length === b.length &&\n"
     "      a.every((v, i) => $compare(\"==\", v, b[i]))\n"
     "    );\n"
     "  if (a instanceof Map && b instanceof Map) {\n"
     "    if (a.size !== b.size) return false;\n"
     "    for (const pair of a.entries())\n"
     "      if (!b.has(pair[0]) || !$compare(\"==\", pair[1], b.get(pair[0]))) return "
     "false;\n"
     "    return true;\n"
     "  }\n"
     "  if (a instanceof Set && b instanceof Set)\n"
     "    return a.size === b.size && Array.from(a).every((x) => b.has(x));\n"
     "  if (\n"
     "    (typeof a === \"boolean\" && typeof b === \"number\") ||\n"
     "    (typeof b === \"boolean\" && typeof a === \"number\")\n"
     "  )\n"
     "    return Number(a) === Number(b);\n"
     "  return false;\n"
     "}\n"},
    {"$method",
     "function $method(x, name, ...args) {\n"
     "  if (x.$type) return x[name](...args);\n"
     "  if (x instanceof Set) {\n"
     "    if (name === \"add\") {\n"
     "      x.add(args[0]);\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"discard\") {\n"
     "      x.delete(args[0]);\n"
     "      return null;\n"
     "    }\n"
     "  }\n"
     "  if (x instanceof Map) {\n"
     "    if (name === \"keys\" || name === \"values\") return {\n"
     "      __len__: () => x.size,\n"
     "      [Symbol.iterator]() { return name === \"keys\" ? x.keys() : x.values(); }\n"
     "    };\n"
     "    if (name === \"items\") return Array.from(x.entries()).map((v) => "
     "$tuple(v));\n"
     "    if (name === \"get\")\n"
     "      return x.has(args[0]) ? x.get(args[0]) : args.length > 1 ? args[1] : "
     "null;\n"
     "    if (name === \"setdefault\") {\n"
     "      if (!x.has(args[0])) x.set(args[0], args.length > 1 ? args[1] : null);\n"
     "      return x.get(args[0]);\n"
     "    }\n"
     "    if (name === \"update\") {\n"
     "      for (const pair of args[0]) x.set(pair[0], pair[1]);\n"
     "      return null;\n"
     "    }\n"
     "  }\n"
     "  if (Array.isArray(x)) {\n"
     "    if (\n"
     "      x.$tuple &&\n"
     "      [\"append\", \"extend\", \"insert\", \"pop\", \"sort\", "
     "\"reverse\"].includes(name)\n"
     "    )\n"
     "      throw $TypeError(\"immutable tuple\");\n"
     "    if (name === \"append\") {\n"
     "      x.push(args[0]);\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"extend\") {\n"
     "      x.push(...$iter(args[0]));\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"insert\") {\n"
     "      x.splice(args[0], 0, args[1]);\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"pop\") return x.splice($index(x, args.length ? args[0] : -1), "
     "1)[0];\n"
     "    if (name === \"sort\") {\n"
     "      x.sort($order);\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"reverse\") {\n"
     "      x.reverse();\n"
     "      return null;\n"
     "    }\n"
     "    if (name === \"count\") return x.filter((v) => $compare(\"==\", v, "
     "args[0])).length;\n"
     "    if (name === \"copy\") return x.slice();\n"
     "  }\n"
     "  if (typeof x === \"string\") {\n"
     "    if (name === \"upper\") return x.toUpperCase();\n"
     "    if (name === \"lower\") return x.toLowerCase();\n"
     "    if (name === \"strip\") return x.trim();\n"
     "    if (name === \"join\") return $list(args[0]).join(x);\n"
     "    if (name === \"replace\") return x.replaceAll(args[0], args[1]);\n"
     "    if (name === \"startswith\") return x.startsWith(args[0]);\n"
     "    if (name === \"endswith\") return x.endsWith(args[0]);\n"
     "    if (name === \"find\") return x.indexOf(args[0]);\n"
     "    if (name === \"split\" && !args.length)\n"
     "      return x\n"
     "        .trim()\n"
     "        .split(/\\s+/)\n"
     "        .filter((v) => v.length);\n"
     "  }\n"
     "  return x[name](...args);\n"
     "}\n"},
    {"$order", "function $order(a, b) {\n"
               "  return a < b ? -1 : a > b ? 1 : 0;\n"
               "}\n"},
    {"$sorted",
     "function $sorted(x, options) {\n"
     "  const a = $list(x),\n"
     "    kw = options ? options.$keywords : {};\n"
     "  const key = kw.key || ((v) => v);\n"
     "  return a.sort((a, b) => $order(key(a), key(b)) * (kw.reverse ? -1 : 1));\n"
     "}\n"},
    {"$reversed", "function $reversed(x) {\n"
                  "  return $list(x).reverse();\n"
                  "}\n"},
    {"$enumerate", "function $enumerate(x, start = 0) {\n"
                   "  return $list(x).map((v, i) => $tuple([start + i, v]));\n"
                   "}\n"},
    {"$zip", "function $zip(...args) {\n"
             "  const arrays = args.map((x) => $list(x));\n"
             "  const out = [];\n"
             "  if (arrays.length)\n"
             "    for (let i = 0; arrays.every((x) => i < x.length); i++)\n"
             "      out.push($tuple(arrays.map((x) => x[i])));\n"
             "  return out;\n"
             "}\n"},
    {"$sum", "function $sum(xs, start = 0) {\n"
             "  let s = start;\n"
             "  for (const v of $iter(xs)) s = $binary(\"+\", s, v);\n"
             "  return s;\n"
             "}\n"},
    {"$min", "function $min(...args) {\n"
             "  return (args.length === 1 ? $list(args[0]) : args).reduce((a, b) => (a "
             "< b ? a : b));\n"
             "}\n"},
    {"$max", "function $max(...args) {\n"
             "  return (args.length === 1 ? $list(args[0]) : args).reduce((a, b) => (a "
             "> b ? a : b));\n"
             "}\n"},
    {"$abs", "function $abs(x) {\n"
             "  return x != null && x.__abs__ ? x.__abs__() : Math.abs(x);\n"
             "}\n"},
    {"$pow", "function $pow(x, y) {\n"
             "  return x ** y;\n"
             "}\n"},
    {"$divmod", "function $divmod(x, y) {\n"
                "  return $tuple([$binary(\"//\", x, y), $binary(\"%\", x, y)]);\n"
                "}\n"},
    {"$round", "function $round(x, n = 0) {\n"
               "  const scale = 10 ** n,\n"
               "    v = x * scale,\n"
               "    f = Math.floor(v);\n"
               "  return (v - f === 0.5 && f % 2 === 0 ? f : Math.round(v)) / scale;\n"
               "}\n"},
    {"$int", "function $int(x = 0) {\n"
             "  const n = Number(x);\n"
             "  if (!Number.isFinite(n)) throw $ValueError(\"invalid integer\");\n"
             "  return Math.trunc(n);\n"
             "}\n"},
    {"$float", "function $float(x = 0) {\n"
               "  return Number(x);\n"
               "}\n"},
    {"$ord", "function $ord(x) {\n"
             "  return x.codePointAt(0);\n"
             "}\n"},
    {"$chr", "function $chr(x) {\n"
             "  return String.fromCodePoint(x);\n"
             "}\n"},
    {"$any", "function $any(xs) {\n"
             "  for (const x of $iter(xs)) if ($bool(x)) return true;\n"
             "  return false;\n"
             "}\n"},
    {"$all", "function $all(xs) {\n"
             "  for (const x of $iter(xs)) if (!$bool(x)) return false;\n"
             "  return true;\n"
             "}\n"},
    {"$map", "function* $map(fn, xs) {\n"
             "  for (const x of $iter(xs)) yield fn(x);\n"
             "}\n"},
    {"$filter", "function* $filter(fn, xs) {\n"
                "  for (const x of $iter(xs)) if ($bool(fn ? fn(x) : x)) yield x;\n"
                "}\n"},
    {"$next", "function $next(it, ...defaults) {\n"
              "  const step = it.next();\n"
              "  if (!step.done) return step.value;\n"
              "  if (defaults.length) return defaults[0];\n"
              "  throw $StopIteration();\n"
              "}\n"},
    {"$isinstance", "function $isinstance(v, t) {\n"
                    "  if (t === $list) return Array.isArray(v) && !v.$tuple;\n"
                    "  if (t === $str) return typeof v === \"string\";\n"
                    "  if (t === $int) return Number.isInteger(v);\n"
                    "  if (t === $dict) return v instanceof Map;\n"
                    "  return v != null && v.$type === t;\n"
                    "}\n"},
    {"$math", "const $math = {\n"
              "  pi: Math.PI,\n"
              "  e: Math.E,\n"
              "  sqrt: (x) => Math.sqrt(x),\n"
              "  ceil: (x) => Math.ceil(x),\n"
              "  floor: (x) => Math.floor(x),\n"
              "  sin: (x) => Math.sin(x),\n"
              "  cos: (x) => Math.cos(x),\n"
              "  log: (x) => Math.log(x),\n"
              "  exp: (x) => Math.exp(x),\n"
              "  pow: (x, y) => Math.pow(x, y),\n"
              "  fabs: (x) => Math.abs(x)\n"
              "};\n"},
    {"$asyncio", "const $asyncio = { run: async (task) => await task };\n"
                 "\n"},
    {"$unpack", "function $unpack(value, count, star) {\n"
                "  const items = $list(value);\n"
                "  if (star < 0 ? items.length !== count : items.length < count - 1)\n"
                "    throw $ValueError(\"unpack length mismatch\");\n"
                "  if (star >= 0) {\n"
                "    const size = items.length - count + 1;\n"
                "    items.splice(star, size, items.slice(star, star + size));\n"
                "  }\n"
                "  return items;\n"
                "}\n"},
};
