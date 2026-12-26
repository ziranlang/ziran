import {
  array,
  assign,
  expr,
  field,
  index,
  invoke,
  list,
  member,
  method,
  probe,
  step,
  value,
  variable,
  type Arg,
  type Expr
} from "./expressions.ts";
import { statusAliases } from "./requests_status.ts";

const req = (name: string) => ({ ...member("req", name), py: `requests.${name}` });
const call = (name: string, ...args: Arg[]) => invoke(req(name), ...args);
const sub = (ns: string, name: string, ...args: Arg[]) =>
  method(req(ns), name, ...args);
const endpoint = (path: string) =>
  expr(
    `HTTP_BASE + "${path}"`,
    `HTTP_BASE + "${path}"`,
    `HTTP_BASE .. "${path}"`,
    `HTTP_BASE "${path}"`
  );
const entry = (key: string, x: Arg) => {
  const a = value(x);
  return expr(
    `{"${key}": ${a.py}}`,
    `{ "${key}": ${a.ts} }`,
    x === null
      ? `(function() local record=table.torecord({}); record["${key}"]=nil; return record end)()`
      : `table.torecord({["${key}"] = ${a.lua}})`,
    `zx_props("${key}", ${a.c})`
  );
};
const item = (obj: Expr, key: string) => ({
  ...field(obj, key),
  py: `${obj.py}["${key}"]`,
  ts: `${obj.ts}["${key}"]`
});
const keywords = (name: string, x: Arg) => {
  const a = value(x);
  return expr(
    `${name}=${a.py}`,
    `{$keywords:{${name}:${a.ts}}}`,
    `table.torecord({["$keywords"]=${entry(name, x).lua}})`,
    `zx_props("$keywords",zx_props("${name}",${a.c}))`
  );
};
// Keep a JSON conversion exception as a failed observation so later probes
// still run. The reference executes the same guarded expression.
const pythonErrorObservation = (test: ReturnType<typeof probe>) => ({
  ...test,
  pySetup: [
    "try:",
    ...(test.pySetup ?? []).map((line) => `    ${line}`),
    `    observation = ${test.py}`,
    "except Exception as error:",
    '    observation = ["raised", type(error).__name__]'
  ],
  py: "observation"
});
const url = "https://example.org/foo/bar?x=2#top",
  q = entry("term", "one + two"),
  echo = endpoint("/echo"),
  lines = endpoint("/lines");
const session = () => call("Session"),
  prepared = () => method(call("Request", "post", url), "prepare"),
  p = variable("p"),
  r = variable("r"),
  s = variable("s");
const attr = (x: Expr, ...names: string[]) =>
  array(...names.map((name) => field(x, name)));
const json = (x: Expr, key: string) => item(method(x, "json"), key);
const header = (x: Expr, key: string) => item(field(x, "headers"), key);
const init = assign("p", prepared()),
  open = assign("s", session());
const redir = call("head", endpoint("/redirect"));
const response = (key: string, x: Expr, source = call("get", lines)) =>
  probe(`Response.${key}`, x, [assign("r", source)]);
const change = (key: string, observe: Expr, ...args: Arg[]) =>
  probe(`PreparedRequest.${key}`, observe, [init, step(method(p, key, ...args))]);
const exceptionNames = [
  "ConnectTimeout",
  "ConnectionError",
  "DependencyWarning",
  "FileModeWarning",
  "HTTPError",
  "ReadTimeout",
  "RequestException",
  "RequestsDependencyWarning",
  "Timeout",
  "TooManyRedirects",
  "URLRequired"
];
const verbs = ["get", "head", "post", "put", "patch", "delete", "options", "request"];
const args = (verb: string): Arg[] =>
  verb === "request"
    ? ["PUT", echo]
    : verb === "get"
      ? [echo, q]
      : ["post", "put", "patch"].includes(verb)
        ? [echo, `body-${verb}`]
        : [echo];
const runVerb = (verb: string, bound: boolean) => {
  const x = bound
    ? method(
        session(),
        verb,
        ...(verb === "get" ? [endpoint("/echo?term=one+%2B+two")] : args(verb))
      )
    : call(verb, ...args(verb));
  return probe(
    (bound ? "Session." : "") + verb,
    verb === "head"
      ? array(field(r, "status_code"), header(r, "Content-Type"))
      : array(json(r, "method"), json(r, "query"), json(r, "body")),
    [assign("r", x)]
  );
};
const hook = (ctor: string, add: boolean) => {
  const addHook = method(p, "register_hook", "response", req("get")),
    remove = method(p, "deregister_hook", "response", req("get"));
  return probe(
    `${ctor}.${add ? "register" : "deregister"}_hook`,
    add ? remove : array(remove, remove),
    [assign("p", call(ctor)), step(addHook)]
  );
};
const jsonFailure = (
  document: string,
  i: number | string,
  bytes = [...Buffer.from(document, "utf8")],
  encoding: string | null = "utf-8"
) => {
  const packed = invoke(member("st", "pack"), `${bytes.length}B`, ...bytes);
  return probe(
    "Response.json",
    array(
      ...["msg", "doc", "pos", "lineno", "colno"].map((key) =>
        field(variable("failure"), key)
      ),
      index(field(variable("failure"), "args"), 0)
    ),
    [
      assign("r", call("Response")),
      expr(
        `r._content = ${packed.py}`,
        `r._content = ${packed.ts};`,
        `r._content = ${packed.lua}`,
        `zx_set(r,"_content",${packed.c});`
      ),
      expr(
        `r.encoding = ${value(encoding).py}`,
        `r.encoding = ${value(encoding).ts};`,
        `r.encoding = ${value(encoding).lua}`,
        `zx_set(r,"encoding",${value(encoding).c});`
      ),
      expr(
        `try:\n        r.json()\n    except requests.JSONDecodeError as error:\n        failure = error`,
        `let failure: any; try { r.json(); } catch (error: any) { failure = error; }`,
        `local ok,failure=pcall(r.json)`,
        `Value failure=zx_get(zxv_protect(zx_get(r,"json")),1);`
      )
    ],
    `response-json-malformed-${i}`
  );
};
const wideBytes = (document: string, width: number, little: boolean, bom: boolean) => {
  const out: number[] = [];
  const put = (code: number) => {
    const unit = Array.from({ length: width }, (_, i) => (code >>> (8 * i)) & 255);
    out.push(...(little ? unit : unit.reverse()));
  };
  if (bom) {
    put(0xfeff);
  }
  for (const char of document) {
    let code = char.codePointAt(0)!;
    if (width === 2 && code > 0xffff) {
      code -= 0x10000;
      put(0xd800 + (code >> 10));
      put(0xdc00 + (code & 1023));
    } else {
      put(code);
    }
  }
  return out;
};
const packedBytes = (bytes: number[]) =>
  invoke(member("st", "pack"), `${bytes.length}B`, ...bytes);
const responseField = (name: string, x: Arg) => {
  const item = value(x);
  return expr(
    `r.${name} = ${item.py}`,
    `r.${name} = ${item.ts};`,
    `r.${name} = ${item.lua}`,
    `zx_set(r,${JSON.stringify(name)},${item.c});`
  );
};
const objectField = (object: Expr, name: string, x: Arg) => {
  const item = value(x);
  return expr(
    `${object.py}.${name} = ${item.py}`,
    `${object.ts}.${name} = ${item.ts};`,
    `${object.lua}["${name}"] = ${item.lua}`,
    `zx_set(${object.c},"${name}",${item.c});`
  );
};
const closeResponse = (consumed: boolean, release: string) => {
  const events = variable("events"),
    raw = variable("raw");
  const callback = (event: string) =>
    invoke(member("fn", "partial"), field(events, "append"), event);
  return probe(
    "Response.close",
    array(
      variable("first"),
      variable("second"),
      array(
        method(events, "__len__"),
        method(events, "count", "close"),
        method(events, "count", "release")
      ),
      field(r, "_content_consumed"),
      expr(
        "r._content is False",
        "r._content === false",
        "r._content == false",
        'zx_bool(zx_equal(zx_get(r,"_content"),zx_bool(0)))'
      )
    ),
    [
      assign("events", {
        ...invoke(member("col", "deque")),
        py: "collections.deque()"
      }),
      assign("raw", call("Response")),
      objectField(raw, "close", callback("close")),
      ...(release === "absent"
        ? []
        : [
            objectField(
              raw,
              "release_conn",
              release === "none" ? null : callback("release")
            )
          ]),
      assign("r", call("Response")),
      responseField("raw", raw),
      responseField("_content_consumed", consumed),
      assign("first", method(r, "close")),
      assign("second", method(r, "close"))
    ],
    `response-close-${consumed ? "consumed" : "unconsumed"}-${release}`
  );
};
const chunkCursor = variable("chunks");
const chunkEnd = () => ({
  ...field(method(chunkCursor, "next"), "done"),
  py: 'next(chunks, "exhausted") == "exhausted"'
});
const cachedChunks = (suffix: string, bytes: number[], size: Arg, count: number) =>
  probe(
    "Response.iter_content",
    array(
      array(...Array.from({ length: count }, (_, i) => variable(`chunk${i}`))),
      expr(
        "iter(chunks) is chunks",
        "chunks.__iter__() === chunks",
        "chunks.__iter__() == chunks",
        'zx_bool(zx_equal(zx_method(chunks,"__iter__"),chunks))'
      ),
      chunkEnd(),
      chunkEnd(),
      field(r, "_content_consumed")
    ),
    [
      assign("r", call("Response")),
      responseField("_content", packedBytes(bytes)),
      responseField("_content_consumed", true),
      responseField("encoding", "utf-8"),
      assign("chunks", method(r, "iter_content", size, true)),
      ...Array.from({ length: count }, (_, i) =>
        assign(`chunk${i}`, {
          ...field(method(chunkCursor, "next"), "value"),
          py: "next(chunks)"
        })
      )
    ],
    `response-cached-chunks-${suffix}`
  );
const jsonEncoded = (bytes: number[], suffix: string) => {
  const packed = packedBytes(bytes);
  return probe(
    "Response.json",
    array(
      json(r, "greeting"),
      json(r, "n"),
      field(r, "encoding"),
      field(r, "_content_consumed")
    ),
    [
      assign("r", call("Response")),
      expr(
        `r._content = ${packed.py}`,
        `r._content = ${packed.ts};`,
        `r._content = ${packed.lua}`,
        `zx_set(r,"_content",${packed.c});`
      )
    ],
    `response-json-encoding-${suffix}`
  );
};
const jsonSetup = (document: string) => {
  const packed = packedBytes([...Buffer.from(document, "utf8")]);
  return [
    assign("r", call("Response")),
    expr(
      `r._content = ${packed.py}`,
      `r._content = ${packed.ts};`,
      `r._content = ${packed.lua}`,
      `zx_set(r,"_content",${packed.c});`
    )
  ];
};
const jsonOption = (
  document: string,
  suffix: string,
  option?: Expr,
  observe = variable("decoded")
) =>
  probe(
    "Response.json",
    observe,
    [
      ...jsonSetup(document),
      assign("decoded", method(r, "json", ...(option ? [option] : [])))
    ],
    `response-json-option-${suffix}`
  );
const jsonRejected = (document: string, suffix: string, option: Expr) =>
  probe(
    "Response.json",
    expr(
      "[type(failure).__name__, str(failure)]",
      "[failure.kind, failure.message]",
      "table.array(failure.kind, failure.message)",
      'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"))'
    ),
    [
      ...jsonSetup(document),
      expr(
        `try:\n        r.json(${option.py})\n    except Exception as error:\n        failure = error`,
        `let failure: any; try { r.json(${option.ts}); } catch (error: any) { failure = error; }`,
        `local ok,failure=pcall(r.json,${option.lua})`,
        `Value failure=zx_get(zxv_protect(zx_call(fn(partial),zx_get(r,"json"),${option.c})),1);`
      )
    ],
    `response-json-option-rejected-${suffix}`
  );
const exceptionMembers = (name: string) => {
  const error = variable("err");
  const warning = name.endsWith("Warning");
  const ctor =
    name === "JSONDecodeError"
      ? call(name, "bad", "x", 0)
      : warning
        ? call(name, "warning")
        : call(name, 5, "broken", "source", null, "target");
  const check = (key: string, result: Expr, ...steps: Expr[]) =>
    probe(`${name}.${key}`, result, [assign("err", ctor), ...steps]);
  return [
    check("args", field(error, "args")),
    check(
      "add_note",
      field(error, "__notes__"),
      step(method(error, "add_note", "first")),
      step(method(error, "add_note", "second"))
    ),
    check(
      "with_traceback",
      expr(
        "cleared is err",
        "cleared === err",
        "cleared == err",
        "zx_bool(zx_equal(cleared,err))"
      ),
      assign("cleared", method(error, "with_traceback", null))
    ),
    ...(warning
      ? []
      : [
          ...["errno", "filename", "filename2", "strerror"].map((key) =>
            check(key, field(error, key))
          ),
          check(
            "characters_written",
            field(error, "characters_written"),
            objectField(error, "characters_written", 17)
          )
        ])
  ];
};

const handlerMembers = () => {
  const h = variable("handler"),
    formatter = variable("formatter"),
    unquote = member("up", "unquote");
  const check = (key: string, result: Expr, ...steps: Expr[]) =>
    probe(`NullHandler.${key}`, result, [
      assign("handler", call("NullHandler")),
      ...steps
    ]);
  const add = step(method(h, "addFilter", unquote));
  const named = step(method(h, "set_name", "quiet"));
  const configure = [
    assign("formatter", call("Request")),
    objectField(formatter, "format", unquote),
    step(method(h, "setFormatter", formatter))
  ];
  return [
    ...["acquire", "release", "flush"].map((key) => check(key, method(h, key))),
    ...["handle", "emit"].map((key) => check(key, method(h, key, "message"))),
    check(
      "handleError",
      variable("handled"),
      objectField(req("logging"), "raiseExceptions", false),
      assign("handled", method(h, "handleError", "message")),
      objectField(req("logging"), "raiseExceptions", true)
    ),
    check("close", field(h, "_closed"), step(method(h, "close"))),
    check(
      "createLock",
      field(h, "lock"),
      objectField(h, "lock", 1),
      step(method(h, "createLock"))
    ),
    check("name", field(h, "name"), named),
    check("set_name", field(h, "name"), named),
    check("get_name", method(h, "get_name"), objectField(h, "name", "client")),
    check("setLevel", field(h, "level"), step(method(h, "setLevel", "ERROR"))),
    check("format", method(h, "format", "a%20b"), ...configure),
    check(
      "setFormatter",
      method(field(h, "formatter"), "format", "log%21"),
      ...configure
    ),
    check("filter", array(method(h, "filter", ""), method(h, "filter", "ok")), add),
    check(
      "addFilter",
      expr(
        "len(handler.filters)",
        "handler.filters.length",
        "#handler.filters",
        'zx(zx_length(zx_get(handler,"filters")))'
      ),
      add,
      add
    ),
    check(
      "removeFilter",
      method(h, "filter", ""),
      add,
      step(method(h, "removeFilter", unquote))
    )
  ];
};

export const requestCases = [
  ...[...exceptionNames, "JSONDecodeError"].flatMap(exceptionMembers),
  ...handlerMembers(),
  ...[false, true].flatMap((consumed) =>
    ["absent", "none", "callback"].map((release) => closeResponse(consumed, release))
  ),
  ...[
    ["none", null, 1],
    ["zero", 0, 1],
    ["negative", -2, 1],
    ["true", true, 6],
    ["false", false, 1],
    ["one", 1, 6],
    ["three", 3, 2],
    ["large", 20, 1]
  ].map(([suffix, size, count]) =>
    cachedChunks(
      String(suffix),
      [97, 98, 99, 100, 101, 102],
      size as Arg,
      Number(count)
    )
  ),
  ...[1, 2, 3, 4].map((size) =>
    cachedChunks(
      `utf8-${size}`,
      [97, 226, 130, 172, 240, 159, 146, 169, 255, 226],
      size,
      size <= 2 ? 5 : 4
    )
  ),
  cachedChunks("empty", [], 1, 0),
  probe(
    "Response.iter_content",
    expr(
      "[type(failure).__name__, str(failure)]",
      "[failure.kind, failure.message]",
      "table.array(failure.kind, failure.message)",
      'zx_list(zx_get(failure,"kind"),zx_get(failure,"message"))'
    ),
    [
      assign("r", call("Response")),
      expr(
        'try:\n        r.iter_content("2")\n    except TypeError as error:\n        failure = error',
        'let failure: any; try { r.iter_content("2"); } catch(error: any) { failure = error; }',
        'local ok, failure = pcall(r.iter_content, "2")',
        'Value failure=zx_get(zxv_protect(zx_call(fn(partial),zx_get(r,"iter_content"),"2")),1);'
      )
    ],
    "response-chunks-string-size"
  ),
  jsonOption(
    "[-0,123456789012345678901,42]",
    "raw-integers",
    keywords("parse_int", member("up", "unquote"))
  ),
  jsonOption(
    "[1.25E+02,-0.0,2e-3]",
    "raw-floats",
    keywords("parse_float", member("up", "unquote"))
  ),
  jsonOption(
    "[NaN,Infinity,-Infinity]",
    "raw-constants",
    keywords("parse_constant", member("up", "unquote"))
  ),
  jsonOption(
    '{"x":1,"x":2,"nested":{"é":"😀"}}',
    "object-hook",
    keywords("object_hook", member("up", "urlencode"))
  ),
  jsonOption(
    '{"x":1,"x":2,"é":"😀"}',
    "ordered-pairs-hook",
    keywords("object_pairs_hook", member("up", "urlencode"))
  ),
  jsonOption(
    "{}",
    "empty-object-hook",
    keywords("object_hook", member("up", "urlencode"))
  ),
  jsonOption(
    "[NaN,Infinity,-Infinity]",
    "nonfinite-defaults",
    undefined,
    expr(
      "[decoded[0] != decoded[0], decoded[1] > 0, decoded[2] < 0]",
      "[decoded[0] != decoded[0], decoded[1] > 0, decoded[2] < 0]",
      "table.array(decoded[1] ~= decoded[1], decoded[2] > 0, decoded[3] < 0)",
      "zx_list(zx_bool(!zx_equal(zx_get(decoded,0),zx_get(decoded,0))),zx_bool(zx_number(zx_get(decoded,1))>0),zx_bool(zx_number(zx_get(decoded,2))<0))"
    )
  ),
  ...[false, null, 0].map((strict, i) =>
    jsonOption('"line\nfeed\u0000"', `raw-control-${i}`, keywords("strict", strict))
  ),
  jsonOption('"line\nfeed"', "empty-strict-sequence", keywords("strict", array())),
  jsonOption("1", "empty-integer-callback", keywords("parse_int", array())),
  jsonOption("1", "false-integer-callback", keywords("parse_int", 0)),
  jsonOption("1.5", "false-float-callback", keywords("parse_float", false)),
  jsonOption(
    '{"__proto__":{"x":1},"constructor":2,"$type":"payload"}',
    "reserved-record-keys"
  ),
  jsonOption(
    '"\\uD800x"',
    "lone-surrogate",
    undefined,
    expr(
      "len(decoded) == 2 and ord(decoded[0]) == 55296 and ord(decoded[1]) == 120",
      'decoded === "\\ud800x"',
      `v.Values.length(decoded) == 2 and v.Values.json(decoded) == '\"\\\\ud800x\"'`,
      'zx_bool(zx_length(decoded)==2 && zx_number(zx_method(decoded,"charCodeAt",0))==55296 && zx_number(zx_method(decoded,"charCodeAt",1))==120)'
    )
  ),
  ...[
    ['"\\u"', "empty"],
    ['"\\u1"', "one"],
    ['"\\u12"', "two"],
    ['"\\u123"', "three"],
    ['"\\u1234', "no-close"],
    ['"\\uD800\\u12"', "second-short"],
    ['"\\uD83D\\uDE00"x', "astral-extra"]
  ].map(([document, suffix]) => jsonFailure(document, `unicode-short-${suffix}`)),
  ...[
    ["1", "unknown", keywords("bad", true)],
    ["bad", "unknown-before-grammar", keywords("bad", true)],
    ["{}", "object-hook-zero", keywords("object_hook", 0)],
    ["{}", "object-pairs-hook-false", keywords("object_pairs_hook", false)],
    ["1", "integer-callback-string", keywords("parse_int", "bad")],
    ["1", "decoder-zero", keywords("cls", 0)],
    ['"line\nfeed"', "strict-sequence", keywords("strict", array(1))],
    [
      '"line\nfeed"',
      "strict-nan",
      keywords("strict", expr('float("nan")', "NaN", "(0/0)", "zx(0.0 / 0.0)"))
    ],
    ["1", "duplicate-self", keywords("self", null)]
  ].map(([document, suffix, option]) =>
    jsonRejected(document as string, suffix as string, option as Expr)
  ),
  ...[2, 4].flatMap((width) =>
    [false, true].flatMap((little) =>
      [false, true].flatMap((bom) => [
        jsonEncoded(
          wideBytes('{"greeting":"Aé界😀","n":7}', width, little, bom),
          `${width}-${little}-${bom}`
        ),
        jsonFailure(
          '{"😀":1,}',
          `wide-${width}-${little}-${bom}`,
          wideBytes('{"😀":1,}', width, little, bom),
          null
        )
      ])
    )
  ),
  jsonEncoded(
    [239, 187, 191, ...Buffer.from('{"greeting":"Aé界😀","n":7}')],
    "utf8-bom"
  ),
  ...[
    [],
    [65],
    [0],
    [0, 65, 0],
    [65, 0, 65],
    [0, 0, 0],
    [65, 0, 0, 0],
    [0, 0, 0, 65],
    [0, 65, 0, 65],
    [65, 0, 65, 0],
    [0, 0, 65, 65],
    [255, 254, 0, 0],
    [0, 0, 254, 255],
    [239, 187, 191, 65],
    [255, 254],
    [254, 255]
  ].map((bytes, i) =>
    probe(
      "utils",
      sub("utils", "guess_json_utf", packedBytes(bytes)),
      [],
      `utils-json-encoding-${i}`
    )
  ),
  ...[
    "",
    " ",
    "{",
    "[",
    '{"a" 1}',
    '{"a":}',
    "{a:1}",
    "[1 2]",
    '{"a":1,}',
    "[1,]",
    '"unfinished',
    '"backslash\\',
    '"\\q"',
    '"\\u00X0"',
    '"line\nfeed"',
    '"nul\u0000inside"',
    "01",
    "1.",
    "1e+",
    "true false",
    '{"😀": 1,}',
    '["😀",\n {"b":2 x}]',
    "\ufeff{}"
  ].map((document, i) => jsonFailure(document, i)),
  ...statusAliases.map(([code, names]) =>
    probe(
      "codes",
      array(
        ...names
          .flatMap((name) =>
            name.startsWith("\\") || name.startsWith("/")
              ? [name]
              : [name, name.toUpperCase()]
          )
          .map((name) => {
            const key = JSON.stringify(name);
            return expr(
              `getattr(requests.codes, ${key})`,
              `req.codes[${key}]`,
              `req.codes[${key}]`,
              `zx_get(req(codes), ${key})`
            );
          })
      ),
      [],
      `codes-aliases-${code}`
    )
  ),
  ...exceptionNames.map((name) =>
    probe(name, index(field(call(name, `failed ${name}`), "args"), 0))
  ),
  probe(
    "JSONDecodeError",
    attr(call("JSONDecodeError", "bad", "a\nb", 2), "msg", "lineno", "colno", "pos")
  ),
  probe("NullHandler", field(call("NullHandler", 30), "level")),
  probe("PreparedRequest", field(call("PreparedRequest"), "body")),
  probe("Response", field(call("Response"), "status_code")),
  probe("Session", attr(session(), "verify", "stream", "trust_env", "max_redirects")),
  probe("session", header(call("session"), "Accept")),
  probe("adapters", field(sub("adapters", "HTTPAdapter", 3, 8), "_pool_maxsize")),
  probe("api", json(sub("api", "get", echo), "path")),
  probe(
    "auth",
    header(
      invoke(sub("auth", "HTTPBasicAuth", "alice", "secret"), prepared()),
      "Authorization"
    )
  ),
  probe("certs", sub("certs", "where")),
  probe("chardet_version", req("chardet_version")),
  probe("charset_normalizer_version", req("charset_normalizer_version")),
  probe("check_compatibility", call("check_compatibility", "1.26", "5.0.0", null)),
  probe("compat", sub("compat", "urljoin", url, "../next")),
  probe(
    "cookies",
    method(sub("cookies", "cookiejar_from_dict", entry("sid", "abc")), "get", "sid")
  ),
  probe(
    "exceptions",
    index(field(sub("exceptions", "InvalidURL", "bad URL"), "args"), 0)
  ),
  ...["ConnectTimeout", "JSONDecodeError", "MissingSchema", "FileModeWarning"].map(
    (name) =>
      probe(
        "exceptions",
        field(index(field(field(req("exceptions"), name), "__bases__"), 1), "__name__"),
        [],
        `exception-secondary-base-${name}`
      )
  ),
  probe("hooks", item(sub("hooks", "default_hooks"), "response")),
  probe("logging", sub("logging", "getLevelName", 30)),
  probe(
    "models",
    field(method(sub("models", "Request", "put", url), "prepare"), "path_url")
  ),
  probe(
    "packages",
    field(
      method(field(field(req("packages"), "urllib3"), "util"), "parse_url", url),
      "request_uri"
    )
  ),
  probe("sessions", header(sub("sessions", "Session"), "Connection")),
  probe("ssl", attr(req("ssl"), "CERT_REQUIRED", "CERT_OPTIONAL", "CERT_NONE")),
  probe("status_codes", field(field(req("status_codes"), "codes"), "created")),
  probe(
    "structures",
    method(
      sub("structures", "CaseInsensitiveDict", entry("Key", "value")),
      "get",
      "kEy"
    )
  ),
  probe(
    "urllib3",
    field(method(field(req("urllib3"), "util"), "parse_url", url), "scheme")
  ),
  probe("utils", item(sub("utils", "default_headers"), "User-Agent")),
  probe(
    "warnings",
    field(
      sub("warnings", "WarningMessage", "check", req("FileModeWarning"), "app.py", 7),
      "lineno"
    )
  ),
  ...verbs.flatMap((v) => [runVerb(v, false), runVerb(v, true)]),
  ...["Request", "PreparedRequest"].flatMap((c) => [hook(c, true), hook(c, false)]),
  probe("Request.prepare", attr(prepared(), "method", "url", "path_url")),
  probe(
    "PreparedRequest.copy",
    array(field(p, "method"), field(variable("dup"), "method")),
    [
      init,
      assign("dup", method(p, "copy")),
      step(method(variable("dup"), "prepare_method", "delete"))
    ]
  ),
  probe(
    "PreparedRequest.path_url",
    field(
      method(call("Request", "GET", "https://example.org?q=x#skip"), "prepare"),
      "path_url"
    )
  ),
  probe("PreparedRequest.prepare", attr(p, "method", "url"), [
    assign("p", call("PreparedRequest")),
    step(method(p, "prepare", "patch", "https://example.org"))
  ]),
  change(
    "prepare_auth",
    header(p, "Authorization"),
    sub("auth", "HTTPBasicAuth", "a", "b")
  ),
  change("prepare_body", array(field(p, "body"), header(p, "Content-Type")), q, null),
  change("prepare_content_length", header(p, "Content-Length"), "a sample body"),
  change("prepare_cookies", header(p, "Cookie"), entry("token", "xyz")),
  change("prepare_headers", header(p, "Accept"), entry("Accept", "text/plain")),
  change(
    "prepare_hooks",
    method(p, "deregister_hook", "response", req("get")),
    entry("response", array(req("get")))
  ),
  change("prepare_method", field(p, "method"), "delete"),
  change("prepare_url", field(p, "url"), "https://EXAMPLE.org/a b?q=x#part", q),
  response("apparent_encoding", field(r, "apparent_encoding")),
  response("close", method(r, "close")),
  response("content", index(field(r, "content"), 2)),
  response(
    "is_permanent_redirect",
    field(r, "is_permanent_redirect"),
    call("head", endpoint("/permanent"))
  ),
  response("is_redirect", field(r, "is_redirect"), redir),
  probe(
    "Response.iter_content",
    array(...[0, 1, 2].map((i) => variable(`chunk${i}`))),
    [
      assign("r", call("get", lines)),
      assign("chunks", method(r, "iter_content", 4, true)),
      ...[0, 1, 2].map((i) =>
        assign(`chunk${i}`, {
          ...field(method(variable("chunks"), "next"), "value"),
          py: "next(chunks)"
        })
      )
    ]
  ),
  response("iter_lines", list(method(r, "iter_lines", 2, true))),
  response("json", json(r, "body"), call("post", echo, q)),
  response("links", item(item(field(r, "links"), "next"), "url")),
  response("next", field(field(r, "next"), "path_url"), redir),
  response("ok", field(r, "ok"), call("get", endpoint("/status/404"))),
  response("raise_for_status", method(r, "raise_for_status")),
  response("text", field(r, "text")),
  probe("Session.close", method(session(), "close")),
  probe(
    "Session.get_adapter",
    field(method(session(), "get_adapter", url), "_pool_connections")
  ),
  probe("Session.get_redirect_target", method(session(), "get_redirect_target", redir)),
  probe(
    "Session.merge_environment_settings",
    item(
      method(
        session(),
        "merge_environment_settings",
        echo,
        entry("http", "http://example.org"),
        true,
        false,
        null
      ),
      "verify"
    )
  ),
  probe("Session.mount", field(method(s, "get_adapter", url), "_pool_maxsize"), [
    open,
    step(
      method(
        s,
        "mount",
        "https://example.org/foo/",
        sub("adapters", "HTTPAdapter", 2, 23)
      )
    )
  ]),
  probe(
    "Session.prepare_request",
    header(method(session(), "prepare_request", call("Request", "GET", url)), "Accept")
  ),
  probe(
    "Session.rebuild_auth",
    method(field(p, "headers"), "get", "Authorization", "removed"),
    [
      init,
      step(method(p, "prepare_auth", sub("auth", "HTTPBasicAuth", "u", "pw"))),
      step(method(session(), "rebuild_auth", p, redir))
    ]
  ),
  probe("Session.rebuild_method", field(p, "method"), [
    init,
    step(method(session(), "rebuild_method", p, redir))
  ]),
  probe(
    "Session.rebuild_proxies",
    item(
      method(
        session(),
        "rebuild_proxies",
        prepared(),
        entry("https", "http://example.org")
      ),
      "https"
    )
  ),
  probe(
    "Session.resolve_redirects",
    field(
      index(list(method(s, "resolve_redirects", r, field(r, "request"))), 0),
      "status_code"
    ),
    [open, assign("r", method(s, "head", endpoint("/redirect")))]
  ),
  probe(
    "Session.send",
    json(
      method(s, "send", method(s, "prepare_request", call("Request", "GET", echo))),
      "path"
    ),
    [open]
  ),
  probe(
    "Session.should_strip_auth",
    array(
      method(s, "should_strip_auth", "http://example.org", "https://example.org"),
      method(s, "should_strip_auth", url, "https://other.org/"),
      method(s, "should_strip_auth", url, "http://example.org/")
    ),
    [open]
  ),
  probe(
    "get",
    array(
      field(r, "status_code"),
      json(r, "query"),
      field(index(field(r, "history"), 0), "status_code")
    ),
    [assign("r", call("get", endpoint("/redirect")))],
    "get-follow-redirect"
  ),
  probe(
    "post",
    json(call("post", echo, null, entry("words", array("café", "a:b", "z"))), "body"),
    [],
    "post-json-wire"
  ),
  probe(
    "Response.raise_for_status",
    variable("caught"),
    [
      assign("r", call("get", endpoint("/status/404"))),
      expr(
        `try:\n        r.raise_for_status()\n    except requests.HTTPError:\n        caught = "HTTPError"`,
        `let caught = ""; try { r.raise_for_status(); } catch (error: any) { caught=error.kind; }`,
        `local ok,failure=pcall(r.raise_for_status);local caught=failure.kind`,
        `Value caught=zx_get(zx_get(zxv_protect(zx_get(r,"raise_for_status")),1),"kind");`
      )
    ],
    "response-http-error"
  ),
  ...["", false, 0, array(), entry("unused", null)].map((data, i) =>
    probe(
      "PreparedRequest.prepare_body",
      array(header(p, "Content-Length"), header(p, "Content-Type")),
      [init, step(method(p, "prepare_body", data, null, entry("x", 1)))],
      `prepare-body-json-empty-${i}`
    )
  ),
  probe(
    "PreparedRequest.prepare_url",
    field(p, "url"),
    [init, step(method(p, "prepare_url", "https://User:Pass@EXAMPLE.org/a", null))],
    "prepare-url-userinfo-case"
  ),
  probe(
    "PreparedRequest.prepare_url",
    field(p, "url"),
    [init, step(method(p, "prepare_url", url, entry("x", array(1, null, 2))))],
    "prepare-url-none-sequence"
  ),
  probe(
    "Session.prepare_request",
    method(field(p, "headers"), "get", "Accept", "missing"),
    [
      open,
      assign(
        "p",
        method(
          s,
          "prepare_request",
          call("Request", "GET", url, keywords("headers", entry("aCcEpT", null)))
        )
      )
    ],
    "prepare-request-remove-header"
  ),
  probe(
    "Session.prepare_request",
    field(p, "url"),
    [
      open,
      expr(
        's.params = {"keep":"yes","drop":"no"}',
        's.params = {keep:"yes",drop:"no"};',
        's.params = table.torecord({keep="yes",drop="no"})',
        'zx_set(s,"params",zx_props("keep","yes","drop","no"));'
      ),
      assign(
        "p",
        method(
          s,
          "prepare_request",
          call(
            "Request",
            "GET",
            "https://example.org",
            keywords("params", entry("drop", null))
          )
        )
      )
    ],
    "prepare-request-remove-param"
  ),
  ...[
    entry(
      "upload",
      array(
        "café.bin",
        invoke(member("st", "pack"), "BBB", 97, 0, 122),
        "application/octet-stream",
        entry("X-Part", "yes")
      )
    ),
    entry("caption", array(null, "café")),
    array(array('field\n"', array('line\r\n".txt', "hello")), array("omitted", null))
  ].flatMap((files, i) =>
    [false, true].map((bound) =>
      probe(
        bound ? "Session.post" : "post",
        json(r, "parts"),
        [
          assign(
            "r",
            invoke(
              bound ? field(session(), "post") : req("post"),
              endpoint("/multipart"),
              expr(
                `data={"tag":["one",None,"two"]}, files=${files.py}`,
                `{$keywords:{data:{tag:["one",null,"two"]},files:${files.ts}}}`,
                `table.torecord({["$keywords"]=table.torecord({data=table.torecord({tag=table.array("one",nil,"two")}),files=${files.lua}})})`,
                `zx_props("$keywords",zx_props("data",zx_props("tag",zx_list("one",zx_null(),"two")),"files",${files.c}))`
              )
            )
          )
        ],
        `${bound ? "session-" : ""}multipart-wire-${i}`
      )
    )
  ),
  probe(
    "Response.ok",
    field(r, "ok"),
    [
      assign("r", call("Response")),
      expr(
        "r.status_code = 503",
        "r.status_code = 503;",
        "r.status_code = 503",
        'zx_set(r,"status_code",503);'
      )
    ],
    "response-ok-live-status"
  ),
  probe(
    "Response.json",
    expr(
      "isinstance(r.json(), dict)",
      'r.json().path === "/echo"',
      'r.json().path == "/echo"',
      'zx_bool(zx_equal(zx_get(zx_method(r,"json"),"path"),"/echo"))'
    ),
    [assign("r", call("get", echo))],
    "response-json-dictionary"
  ),
  ...[false, true].map((saved) =>
    pythonErrorObservation(
      probe(
        "Response.json",
        array(
          expr(
            "isinstance(j, dict)",
            'j["$type"] === "data"',
            'j["$type"] == "data"',
            'zx_bool(zx_equal(zx_get(j,"$type"),"data"))'
          ),
          expr(
            'isinstance(j["items"][0], dict)',
            'j.items[0]["$type"] === "inner"',
            'j.items[1]["$type"] == "inner"',
            'zx_bool(zx_equal(zx_get(zx_get(zx_get(j,"items"),0),"$type"),"inner"))'
          ),
          expr(
            'isinstance(j["items"][0]["items"], dict)',
            "j.items[0].items.value === 9",
            "j.items[1].items.value == 9",
            'zx_bool(zx_equal(zx_get(zx_get(zx_get(zx_get(j,"items"),0),"items"),"value"),9))'
          ),
          item(variable("j"), "$type"),
          item(variable("j"), "kind"),
          item(index(item(variable("j"), "items"), 0), "$type"),
          item(item(index(item(variable("j"), "items"), 0), "items"), "value"),
          item(item(variable("j"), "nested"), "answer")
        ),
        [
          assign("r", call("get", endpoint("/json-shape"))),
          ...(saved ? [assign("f", field(r, "json"))] : []),
          assign("j", saved ? invoke(variable("f")) : method(r, "json"))
        ],
        `response-json-nested-${saved ? "saved" : "direct"}`
      )
    )
  ),
  ...["ISO-8859-1", "ascii", "utf-8"].map((encoding) =>
    probe(
      "Response.text",
      expr(
        `r.text == ${JSON.stringify(encoding === "ISO-8859-1" ? "café\0ÿ" : "caf\ufffd\0\ufffd")}`,
        `r.text === ${JSON.stringify(encoding === "ISO-8859-1" ? "café\0ÿ" : "caf\ufffd\0\ufffd")}`,
        `r.text == ${JSON.stringify(encoding === "ISO-8859-1" ? "café\0ÿ" : "caf\ufffd\0\ufffd").replaceAll("\\u0000", "\\000")}`,
        `zx_bool(zx_length(zx_get(r,"text")) == 6 && ${[99, 97, 102, encoding === "ISO-8859-1" ? 233 : 65533, 0, encoding === "ISO-8859-1" ? 255 : 65533].map((code, i) => `zx_number(zx_method(zx_get(r,"text"),"charCodeAt",${i})) == ${code}`).join(" && ")})`
      ),
      [
        assign("r", call("Response")),
        expr(
          `r._content = struct.pack("BBBBBB",99,97,102,233,0,255)\n    r.encoding = ${JSON.stringify(encoding)}`,
          `r._content = st.pack("BBBBBB",99,97,102,233,0,255); r.encoding = ${JSON.stringify(encoding)};`,
          `r._content = st.pack("BBBBBB",99,97,102,233,0,255); r.encoding = ${JSON.stringify(encoding)}`,
          `zx_set(r,"_content",zx_call(st(pack),"BBBBBB",99,97,102,233,0,255)); zx_set(r,"encoding",${JSON.stringify(encoding)});`
        )
      ],
      `response-text-${encoding}`
    )
  ),
  probe(
    "Response.content",
    array(...[0, 1, 2, 3, 4, 5].map((i) => index(field(r, "content"), i))),
    [
      assign(
        "r",
        call(
          "post",
          endpoint("/binary"),
          invoke(member("st", "pack"), "BBBBBB", 0, 128, 255, 13, 10, 233)
        )
      )
    ],
    "response-content-binary-roundtrip"
  ),
  ...["is_redirect", "is_permanent_redirect"].map((name) =>
    probe(
      `Response.${name}`,
      field(r, name),
      [
        assign("r", call("Response")),
        expr(
          'r.status_code = 308\n    r.headers["Location"] = "/next"',
          'r.status_code = 308; r.headers.Location = "/next";',
          'r.status_code = 308; r.headers.Location = "/next"',
          'zx_set(r,"status_code",308); zx_set(zx_get(r,"headers"),"Location","/next");'
        )
      ],
      `response-${name}-live-state`
    )
  ),
  probe(
    "Response.links",
    item(item(field(r, "links"), "next"), "url"),
    [
      assign("r", call("Response")),
      expr(
        'r.headers["Link"] = \'</next>; rel="next"\'',
        "r.headers.Link = '</next>; rel=\"next\"';",
        "r.headers.Link = '</next>; rel=\"next\"'",
        'zx_set(zx_get(r,"headers"),"Link","</next>; rel=\\"next\\"");'
      )
    ],
    "response-links-live-headers"
  )
];
