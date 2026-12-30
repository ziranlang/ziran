// The URL Pattern standard.
const PARTS = [
  "protocol",
  "username",
  "password",
  "hostname",
  "port",
  "pathname",
  "search",
  "hash"
];
const SPECIAL = { http: "80", https: "443", ws: "80", wss: "443", ftp: "21", file: "" };
const refuse = (message) => {
  throw new TypeError(message);
};
const escapeRegExp = (text) => text.replace(/[.+*?^${}()[\]|/\\]/g, "\\$&");
const escapePattern = (text) => text.replace(/[+*?:{}()\\]/g, "\\$&");
const nameStart = (c) => c !== undefined && /[\p{ID_Start}$_]/u.test(c);
const namePart = (c) => c !== undefined && /[\p{ID_Continue}$\u200c\u200d]/u.test(c);

// ---- Tokens

/** The tokens of INPUT. With LENIENT a bad one is a token of its own. */
function tokenize(input, lenient) {
  const text = Array.from(input);
  const tokens = [];
  let at = 0;
  const add = (type, end, value) => {
    tokens.push({ type, at, value });
    at = end;
  };
  const bad = (end, message) => {
    if (!lenient) {
      refuse(message);
    }
    add("bad", end, text.slice(at, end).join(""));
  };
  while (at < text.length) {
    const c = text[at];
    if (c === "*") {
      add("asterisk", at + 1, c);
    } else if (c === "+" || c === "?") {
      add("modifier", at + 1, c);
    } else if (c === "{") {
      add("open", at + 1, c);
    } else if (c === "}") {
      add("close", at + 1, c);
    } else if (c === "\\") {
      if (at === text.length - 1) {
        bad(at + 1, "Invalid pattern: a trailing backslash");
      } else {
        add("escaped", at + 2, text[at + 1]);
      }
    } else if (c === ":") {
      let end = at + 1;
      while (end < text.length && (end === at + 1 ? nameStart : namePart)(text[end])) {
        end++;
      }
      if (end === at + 1) {
        bad(end, "Invalid pattern: a name is missing");
      } else {
        add("name", end, text.slice(at + 1, end).join(""));
      }
    } else if (c === "(") {
      let depth = 1;
      let end = at + 1;
      let error = false;
      while (end < text.length && depth) {
        const next = text[end];
        if (next.codePointAt(0) > 127 || (end === at + 1 && next === "?")) {
          error = true;
          break;
        }
        if (next === "\\") {
          end++;
          if (end >= text.length || text[end].codePointAt(0) > 127) {
            error = true;
            break;
          }
        } else if (next === ")") {
          depth--;
        } else if (next === "(") {
          depth++;
          if (text[end + 1] !== "?") {
            error = true;
            break;
          }
        }
        end++;
      }
      if (error || depth || end === at + 2) {
        bad(at + 1, "Invalid pattern: a regular expression group is not valid");
      } else {
        add("regexp", end, text.slice(at + 1, end - 1).join(""));
      }
    } else {
      add("char", at + 1, c);
    }
  }
  tokens.push({ type: "end", at, value: "" });
  return { tokens, text };
}

// ---- Patterns of one part

const OPTIONS = {
  hostname: { delimiter: ".", prefix: "" },
  pathname: { delimiter: "/", prefix: "/" }
};
const PLAIN = { delimiter: "", prefix: "" };
const segment = ({ delimiter }) =>
  delimiter ? `[^${escapeRegExp(delimiter)}]+?` : ".+?";

function parsePattern(input, options, encode) {
  const { tokens } = tokenize(input, false);
  const wildcard = segment(options);
  const parts = [];
  let at = 0;
  let next = 0;
  let pending = "";
  const take = (type) => (tokens[at].type === type ? tokens[at++] : undefined);
  const flush = () => {
    if (pending) {
      parts.push({ type: "fixed", value: encode(pending), modifier: "" });
      pending = "";
    }
  };
  const modifier = () => (take("modifier") ?? take("asterisk"))?.value ?? "";
  const part = (prefix, name, group, suffix, repeat) => {
    if (!name && !group && !repeat) {
      pending += prefix;
      return;
    }
    flush();
    if (!name && !group) {
      if (prefix) {
        parts.push({ type: "fixed", value: encode(prefix), modifier: repeat });
      }
      return;
    }
    let pattern = !group ? wildcard : group.type === "asterisk" ? ".*" : group.value;
    let type = "regexp";
    if (pattern === wildcard) {
      type = "segment";
      pattern = "";
    } else if (pattern === ".*") {
      type = "full";
      pattern = "";
    }
    const title = name ? name.value : String(next++);
    if (parts.some((other) => other.name === title)) {
      refuse(`Invalid pattern: the name '${title}' is there twice`);
    }
    parts.push({
      type,
      value: pattern,
      modifier: repeat,
      name: title,
      prefix: encode(prefix),
      suffix: encode(suffix)
    });
  };
  const text = () => {
    let result = "";
    for (let token; (token = take("char") ?? take("escaped"));) {
      result += token.value;
    }
    return result;
  };
  while (at < tokens.length) {
    const char = take("char");
    const name = take("name");
    const group = take("regexp") ?? (name ? undefined : take("asterisk"));
    if (name || group) {
      let prefix = char?.value ?? "";
      if (prefix && prefix !== options.prefix) {
        pending += prefix;
        prefix = "";
      }
      flush();
      part(prefix, name, group, "", modifier());
      continue;
    }
    const fixed = char ?? take("escaped");
    if (fixed) {
      pending += fixed.value;
      continue;
    }
    if (take("open")) {
      const prefix = text();
      const inner = take("name");
      const matcher = take("regexp") ?? (inner ? undefined : take("asterisk"));
      const suffix = text();
      if (!take("close")) {
        refuse("Invalid pattern: a group is not closed");
      }
      part(prefix, inner, matcher, suffix, modifier());
      continue;
    }
    flush();
    if (!take("end")) {
      refuse("Invalid pattern: an unexpected character");
    }
  }
  return parts;
}

/** The regular expression of PARTS and the names of its groups. */
function expression(parts, options) {
  const names = [];
  let result = "^";
  for (const part of parts) {
    const { type, modifier } = part;
    if (type === "fixed") {
      const text = escapeRegExp(part.value);
      result += modifier ? `(?:${text})${modifier}` : text;
      continue;
    }
    names.push(part.name);
    const body =
      type === "segment" ? segment(options) : type === "full" ? ".*" : part.value;
    const prefix = escapeRegExp(part.prefix);
    const suffix = escapeRegExp(part.suffix);
    if (!prefix && !suffix) {
      result +=
        !modifier || modifier === "?"
          ? `(${body})${modifier}`
          : `((?:${body})${modifier})`;
    } else if (!modifier || modifier === "?") {
      result += `(?:${prefix}(${body})${suffix})${modifier}`;
    } else {
      result += `(?:${prefix}((?:${body})(?:${suffix}${prefix}(?:${body}))*)${suffix})`;
      result += modifier === "*" ? "?" : "";
    }
  }
  return { source: result + "$", names };
}

/** The text of PARTS, as the properties of a pattern show it. */
function patternText(parts, options) {
  let result = "";
  parts.forEach((part, i) => {
    if (part.type === "fixed") {
      const text = escapePattern(part.value);
      result += part.modifier ? `{${text}}${part.modifier}` : text;
      return;
    }
    const custom = !/^\d/.test(part.name);
    const previous = parts[i - 1];
    const next = parts[i + 1];
    let grouping = Boolean(
      part.suffix || (part.prefix && part.prefix !== options.prefix)
    );
    if (
      !grouping &&
      custom &&
      part.type === "segment" &&
      !part.modifier &&
      next &&
      !next.prefix &&
      !next.suffix
    ) {
      grouping =
        next.type === "fixed"
          ? namePart(Array.from(next.value)[0])
          : /^\d/.test(next.name);
    }
    if (!grouping && !part.prefix && previous?.type === "fixed") {
      grouping = options.prefix !== "" && previous.value.endsWith(options.prefix);
    }
    result += (grouping ? "{" : "") + escapePattern(part.prefix);
    if (custom) {
      result += ":" + part.name;
    }
    if (part.type === "regexp") {
      result += `(${part.value})`;
    } else if (part.type === "segment" && !custom) {
      result += `(${segment(options)})`;
    } else if (part.type === "full") {
      const short =
        !custom &&
        (!previous ||
          previous.type === "fixed" ||
          previous.modifier ||
          grouping ||
          part.prefix);
      result += short ? "*" : "(.*)";
    }
    if (
      part.type === "segment" &&
      custom &&
      part.suffix &&
      namePart(Array.from(part.suffix)[0])
    ) {
      result += "\\";
    }
    result += escapePattern(part.suffix) + (grouping ? "}" : "") + part.modifier;
  });
  return result;
}

// ---- The spelling of the parts of a URL

function parsed(address) {
  try {
    return new URL(address);
  } catch {
    return refuse(`Invalid URL part in '${address}'`);
  }
}

function changed(part, value) {
  const url = new URL("https://dummy.test/");
  url[part] = value;
  return url;
}

const encoders = {
  protocol: (value) => value && parsed(value + "://dummy.test").protocol.slice(0, -1),
  username: (value) => value && changed("username", value).username,
  password: (value) => value && changed("password", value).password,
  hostname(value) {
    if (!value) {
      return value;
    }
    if (/[\s#%/:<>?@\\^|]/.test(value.replace(/^\[[\da-f:.]*\]$/i, ""))) {
      refuse(`Invalid hostname '${value}'`);
    }
    return value[0] === "[" ? value.toLowerCase() : parsed("https://" + value).hostname;
  },
  port(value) {
    if (value && (!/^\d+$/.test(value) || Number(value) > 65535)) {
      refuse(`Invalid port '${value}'`);
    }
    return value && String(Number(value));
  },
  pathname(value) {
    if (!value) {
      return value;
    }
    const lead = value[0] === "/" ? "" : "/-";
    return changed("pathname", lead + value).pathname.slice(lead.length);
  },
  opaque: (value) => value && parsed("data:" + value).pathname,
  search: (value) => value && changed("search", value).search.slice(1),
  hash: (value) => value && changed("hash", value).hash.slice(1)
};

const portOf = (value, protocol) => {
  const port = encoders.port(value);
  return port !== "" && SPECIAL[protocol] === port ? "" : port;
};

const baseText = (text, pattern) => (pattern ? escapePattern(text) : text);

/** INIT with what its base URL gives, for a pattern or for an address. */
function complete(init, pattern) {
  const result = {};
  if (init.baseURL !== undefined) {
    const base = parsed(String(init.baseURL));
    const missing = (...names) => names.every((name) => init[name] === undefined);
    const inherit = (name, value) => (result[name] = baseText(value, pattern));
    if (missing("protocol")) {
      inherit("protocol", base.protocol.slice(0, -1));
    }
    if (!pattern && missing("protocol", "hostname", "port", "username")) {
      inherit("username", base.username);
      if (missing("password")) {
        inherit("password", base.password);
      }
    }
    if (missing("protocol", "hostname")) {
      inherit("hostname", base.hostname);
    }
    if (missing("protocol", "hostname", "port")) {
      inherit("port", base.port);
    }
    if (missing("protocol", "hostname", "port", "pathname")) {
      inherit("pathname", base.pathname);
    }
    if (missing("protocol", "hostname", "port", "pathname", "search")) {
      inherit("search", base.search.slice(1));
    }
    if (missing("protocol", "hostname", "port", "pathname", "search", "hash")) {
      inherit("hash", base.hash.slice(1));
    }
  }
  const strip = { protocol: /:$/, search: /^\?/, hash: /^#/ };
  for (const part of PARTS) {
    if (init[part] !== undefined) {
      const text = String(init[part]);
      result[part] = strip[part] ? text.replace(strip[part], "") : text;
    }
  }
  if (init.pathname !== undefined && init.baseURL !== undefined) {
    const base = parsed(String(init.baseURL));
    const path = result.pathname;
    const absolute = path[0] === "/" || (pattern && /^(?:\\|\{)\//.test(path));
    if (!absolute && base.pathname[0] === "/") {
      result.pathname = baseText(base.pathname.replace(/[^/]*$/, ""), pattern) + path;
    }
  }
  if (!pattern) {
    const { protocol = "" } = result;
    for (const part of PARTS) {
      if (result[part] !== undefined) {
        const standard =
          part !== "pathname" ||
          !protocol ||
          protocol in SPECIAL ||
          result.pathname[0] === "/";
        result[part] =
          part === "port"
            ? portOf(result.port, protocol)
            : encoders[standard ? part : "opaque"](result[part]);
      }
    }
  }
  return result;
}

/** The parts that the pattern TEXT of a whole address has. */
function splitPattern(input) {
  const { tokens, text } = tokenize(input, true);
  const init = {};
  let state = "init";
  let start = 0;
  let depth = 0;
  let brackets = 0;
  let special = false;
  let at = 0;
  const is = (index, value) =>
    tokens[index]?.value === value &&
    ["char", "escaped", "bad"].includes(tokens[index].type);
  const slashes = () => is(at + 1, "/") && is(at + 2, "/");
  const taken = () => {
    const end = tokens[at].at;
    return text.slice(tokens[start].at, end).join("");
  };
  const change = (next, skip) => {
    if (!["init", "authority"].includes(state)) {
      init[state] = taken();
    }
    if (state !== "init" && next !== "end") {
      const after = (names) => names.includes(state);
      if (
        after(["protocol", "authority", "username", "password"]) &&
        ["port", "pathname", "search", "hash"].includes(next)
      ) {
        init.hostname ??= "";
      }
      if (
        after(["protocol", "authority", "username", "password", "hostname", "port"]) &&
        ["search", "hash"].includes(next)
      ) {
        init.pathname ??= special ? "/" : "";
      }
      if (
        after([
          "protocol",
          "authority",
          "username",
          "password",
          "hostname",
          "port",
          "pathname"
        ]) &&
        next === "hash"
      ) {
        init.search ??= "";
      }
    }
    state = next;
    at += skip;
    start = at;
  };
  const rewind = (next) => {
    at = start;
    state = next;
  };
  const isSearch = () => {
    if (is(at, "?")) {
      return true;
    }
    if (tokens[at].value !== "?") {
      return false;
    }
    const previous = tokens[at - 1];
    return (
      !previous || !["name", "regexp", "close", "asterisk"].includes(previous.type)
    );
  };
  for (; at < tokens.length; at++) {
    if (tokens[at].type === "end") {
      if (state === "init") {
        rewind(
          is(start, "#") ? "hash" : tokens[start].value === "?" ? "search" : "pathname"
        );
        if (state !== "pathname") {
          at++;
          start = at;
        }
        at--;
        continue;
      }
      if (state === "authority") {
        rewind("hostname");
        at--;
        continue;
      }
      change("end", 0);
      break;
    }
    if (tokens[at].type === "open") {
      depth++;
      continue;
    }
    if (depth) {
      if (tokens[at].type !== "close") {
        continue;
      }
      depth--;
    }
    switch (state) {
      case "init":
        if (is(at, ":")) {
          rewind("protocol");
          at--;
        }
        break;
      case "protocol":
        if (is(at, ":")) {
          const scheme = compilePart("protocol", taken(), {});
          special = Object.keys(SPECIAL).some((name) => scheme.regexp.test(name));
          if (slashes()) {
            change("authority", 3);
          } else {
            change(special ? "authority" : "pathname", 1);
          }
          at--;
        }
        break;
      case "authority":
        if (is(at, "@")) {
          rewind("username");
          at--;
        } else if (is(at, "/") || isSearch() || is(at, "#")) {
          rewind("hostname");
          at--;
        }
        break;
      case "username":
        if (is(at, ":")) {
          change("password", 1);
          at--;
        } else if (is(at, "@")) {
          change("hostname", 1);
          at--;
        }
        break;
      case "password":
        if (is(at, "@")) {
          change("hostname", 1);
          at--;
        }
        break;
      case "hostname":
        if (is(at, "[")) {
          brackets++;
        } else if (is(at, "]")) {
          brackets--;
        } else if (is(at, ":") && !brackets) {
          change("port", 1);
          at--;
        } else if (is(at, "/")) {
          change("pathname", 0);
          at--;
        } else if (isSearch()) {
          change("search", 1);
          at--;
        } else if (is(at, "#")) {
          change("hash", 1);
          at--;
        }
        break;
      case "port":
        if (is(at, "/")) {
          change("pathname", 0);
          at--;
        } else if (isSearch()) {
          change("search", 1);
          at--;
        } else if (is(at, "#")) {
          change("hash", 1);
          at--;
        }
        break;
      case "pathname":
        if (isSearch()) {
          change("search", 1);
          at--;
        } else if (is(at, "#")) {
          change("hash", 1);
          at--;
        }
        break;
      case "search":
        if (is(at, "#")) {
          change("hash", 1);
          at--;
        }
        break;
    }
  }
  if (init.hostname !== undefined && init.port === undefined) {
    init.port = "";
  }
  return init;
}

function compilePart(part, text, { ignoreCase, opaque }) {
  const options = opaque ? PLAIN : (OPTIONS[part] ?? PLAIN);
  const encode = encoders[opaque ? "opaque" : part];
  const parts = parsePattern(text, options, encode);
  const { source, names } = expression(parts, options);
  let regexp;
  try {
    regexp = new RegExp(source, ignoreCase ? "vi" : "v");
  } catch {
    refuse(`Invalid ${part} pattern '${text}'`);
  }
  return {
    text: patternText(parts, options),
    regexp,
    names,
    groups: parts.some(({ type }) => type === "regexp")
  };
}

// ---- The class

const objectLike = (value) =>
  value === undefined ||
  value === null ||
  typeof value === "object" ||
  typeof value === "function";

/** The parts of the address or the init INPUT, or undefined when it is not valid. */
function address(input, base) {
  try {
    if (objectLike(input)) {
      const parts = complete(input ?? {}, false);
      return Object.fromEntries(PARTS.map((part) => [part, parts[part] ?? ""]));
    }
    const url = base === undefined ? new URL(input) : new URL(input, base);
    const cut = { protocol: [0, -1], search: [1], hash: [1] };
    return Object.fromEntries(
      PARTS.map((part) => [part, cut[part] ? url[part].slice(...cut[part]) : url[part]])
    );
  } catch {
    return undefined;
  }
}

function match(pattern, input, base) {
  if (objectLike(input) && base !== undefined) {
    refuse("The base URL is only for an address given as text.");
  }
  const text = objectLike(input) ? input : String(input);
  const baseURL = base === undefined ? undefined : String(base);
  const values = address(text, baseURL);
  if (!values) {
    return null;
  }
  const found = { inputs: baseURL === undefined ? [text ?? {}] : [text, baseURL] };
  for (const part of PARTS) {
    const { regexp, names } = pattern.parts[part];
    const groups = regexp.exec(values[part]);
    if (!groups) {
      return null;
    }
    found[part] = {
      input: values[part],
      groups: Object.fromEntries(names.map((name, i) => [name, groups[i + 1]]))
    };
  }
  return Object.fromEntries(Object.entries(found).sort(([a], [b]) => (a < b ? -1 : 1)));
}

class URLPattern {
  constructor(input = {}, base, options) {
    let init = input;
    let more = options;
    if (!objectLike(input)) {
      let baseURL = base;
      if (base !== undefined && objectLike(base) && arguments.length < 3) {
        more = base;
        baseURL = undefined;
      }
      init = splitPattern(String(input));
      if (baseURL === undefined && init.protocol === undefined) {
        refuse(`A base URL must be provided for a relative constructor string.`);
      }
      if (baseURL !== undefined) {
        init.baseURL = String(baseURL);
      }
    } else if (base !== undefined && !objectLike(base)) {
      refuse("The base URL is only for a pattern given as text.");
    } else {
      more = base;
    }
    const ignoreCase = Boolean(dictionary(more, "options").ignoreCase);
    const texts = complete(init ?? {}, true);
    const { protocol } = texts;
    if (protocol in SPECIAL && SPECIAL[protocol] === texts.port) {
      texts.port = "";
    }
    const parts = {};
    for (const part of PARTS) {
      let opaque = false;
      if (part === "pathname") {
        const { regexp, text } = parts.protocol;
        opaque =
          text !== "*" &&
          text !== "" &&
          !Object.keys(SPECIAL).some((name) => regexp.test(name));
      }
      const fold = ignoreCase && ["pathname", "search", "hash"].includes(part);
      parts[part] = compilePart(part, texts[part] ?? "*", { ignoreCase: fold, opaque });
    }
    states.set(this, { kind: "pattern", parts });
  }
  test(input, base) {
    return match(own(this, "pattern"), input, base) !== null;
  }
  exec(input, base) {
    return match(own(this, "pattern"), input, base);
  }
  get hasRegExpGroups() {
    return Object.values(own(this, "pattern").parts).some(({ groups }) => groups);
  }
}
for (const part of PARTS) {
  Object.defineProperty(URLPattern.prototype, part, {
    get() {
      return own(this, "pattern").parts[part].text;
    },
    configurable: true
  });
}

return web({
  URLPattern
});
