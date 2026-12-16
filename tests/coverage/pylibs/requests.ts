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
    `table.torecord({["${key}"] = ${a.lua}})`,
    `zx_props("${key}", ${a.c})`
  );
};
const item = (obj: Expr, key: string) => ({
  ...field(obj, key),
  py: `${obj.py}["${key}"]`,
  ts: `${obj.ts}["${key}"]`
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
export const requestCases = [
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
  response("iter_content", list(method(r, "iter_content", 4, true))),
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
  )
];
