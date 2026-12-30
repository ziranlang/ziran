// The Cookie Store standard, over the cookies that document.cookie shows.
const refuse = (message) => {
  throw new TypeError(message);
};

/** A cookie as the engine keeps it, for a program. */
const listed = ([name, value, path, expires, secure, sameSite, partitioned]) => ({
  domain: null,
  expires: expires === Infinity ? null : expires * 1000,
  name,
  partitioned,
  path,
  sameSite,
  secure,
  value
});

const removed = ([name, , path, , secure, , partitioned]) => ({
  domain: null,
  name,
  partitioned,
  path,
  secure,
  value: undefined
});

const text = (value) => (value === undefined ? undefined : String(value));

/** The cookies that the arguments of get and getAll ask for. */
function find(args, needed) {
  const [query] = args;
  const byName = query === null || (typeof query !== "object" && query !== undefined);
  const { name, url } = byName ? { name: query } : dictionary(query, "parameter 1");
  if (needed && name === undefined && url === undefined) {
    refuse("CookieStoreGetOptions must not be empty");
  }
  if (url !== undefined) {
    const here = new URL(document.URL);
    const there = new URL(String(url), document.baseURI);
    const same = there.origin === here.origin && there.protocol === here.protocol;
    if (!same && String(url) !== `${origin}/`) {
      refuse("URL must match the document URL");
    }
  }
  const wanted = text(name)?.trim();
  const pathname = document.URL.startsWith("about:")
    ? "/"
    : new URL(document.URL).pathname;
  return host("cookies").filter(
    ([title, , path]) =>
      (wanted === undefined || title === wanted) &&
      (pathname === path || pathname.startsWith(path.endsWith("/") ? path : path + "/"))
  );
}

function keep({ name, value, domain, path, expires, sameSite, partitioned }) {
  const title = String(name).trim();
  const content = String(value).trim();
  const bad = /[;\0-\x08\x0a-\x1f\x7f]/;
  if (bad.test(title) || bad.test(content) || title.includes("=")) {
    refuse(
      "Cookie was malformed and could not be stored, due to problem(s) while parsing."
    );
  }
  if (!title && !content) {
    refuse("Cookie name and value both cannot be empty");
  }
  if (!title && content.includes("=")) {
    refuse("Cookie value cannot contain '=' if the name is empty");
  }
  if (domain !== undefined && domain !== null) {
    if (String(domain).startsWith(".")) {
      refuse('Cookie domain cannot start with "."');
    }
    if (String(domain).toLowerCase() !== location.hostname) {
      refuse("Cookie domain must domain-match current host");
    }
  }
  let scope = String(path);
  if (!scope.startsWith("/")) {
    refuse('Cookie path must start with "/"');
  }
  if (
    /^__host-/i.test(title) &&
    (scope !== "/" || (domain !== undefined && domain !== null))
  ) {
    refuse('Cookies with "__Host-" prefix cannot have a domain or another path');
  }
  if (scope.length > 1024 || title.length + content.length > 4096) {
    refuse("The cookie is too long.");
  }
  const kind = String(sameSite);
  if (!["strict", "lax", "none"].includes(kind)) {
    refuse(
      `The provided value '${kind}' is not a valid enum value of type CookieSameSite.`
    );
  }
  const until =
    expires === null || expires === undefined ? Infinity : Number(expires) / 1000;
  host("keep cookie", title, content, scope, until, kind, Boolean(partitioned));
}

function options(value, what) {
  if (typeof value !== "object" || value === null) {
    refuse(`The ${what} is not an object.`);
  }
  if (value.name === undefined) {
    refuse("Required member is undefined.");
  }
  return value;
}

class CookieStore extends Hidden {
  get(...args) {
    return attempt(() => {
      own(this, "cookies");
      const [cookie] = find(args, true);
      return cookie ? listed(cookie) : null;
    });
  }
  getAll(...args) {
    return attempt(() => {
      own(this, "cookies");
      return find(args, false).map(listed);
    });
  }
  set(...args) {
    return attempt(() => {
      own(this, "cookies");
      const [name, value] = args;
      const given = args.length > 1 ? { name, value } : options(name, "cookie");
      if (given.value === undefined) {
        refuse("Required member is undefined.");
      }
      const { domain, path = "/", expires, sameSite = "strict", partitioned } = given;
      keep({
        name: given.name,
        value: given.value,
        domain,
        path,
        expires,
        sameSite,
        partitioned
      });
    });
  }
  delete(...args) {
    return attempt(() => {
      own(this, "cookies");
      const [name] = args;
      const given = typeof name === "object" ? options(name, "cookie") : { name };
      const { domain, path = "/", partitioned } = given;
      const [title, old] = [String(given.name), { expires: 0, sameSite: "strict" }];
      keep({
        name: title,
        value: title ? "" : "deleted",
        domain,
        path,
        partitioned,
        ...old
      });
    });
  }
}
handlers(CookieStore, "change");

const lists = new WeakMap();

class CookieChangeEvent extends Event {
  constructor(type, init) {
    const { changed = [], deleted = [] } = dictionary(init, "parameter 2");
    super(type, init);
    lists.set(this, {
      changed: Object.freeze([...changed]),
      deleted: Object.freeze([...deleted])
    });
  }
  get changed() {
    return lists.get(this).changed;
  }
  get deleted() {
    return lists.get(this).deleted;
  }
}

const cookieStore = create(CookieStore, { kind: "cookies" });

/* The engine calls this for each cookie that a script or a response changes. */
first.push(() =>
  host("watch cookies", (cookie, gone) => {
    const init = gone ? { deleted: [removed(cookie)] } : { changed: [listed(cookie)] };
    task(() => dispatch(cookieStore, new CookieChangeEvent("change", init)));
  })
);

return web({
  cookieStore,
  CookieStore,
  CookieChangeEvent
});
