// The caches of the Service Workers standard. They last as long as the session of the page.
const refuse = (message) => {
  throw new TypeError(message);
};
const requestOf = (value) => (value instanceof Request ? value : new Request(value));
const plain = (address) => address.replace(/#.*$/, "");

/** RECORD's response, as if it had just arrived. */
function answer({ bytes, init, url, type }) {
  const response = new Response(bytes && bytes.slice(0), init);
  for (const [name, value] of Object.entries({ url, type })) {
    Object.defineProperty(response, name, {
      value,
      enumerable: true,
      configurable: true
    });
  }
  return response;
}

function fits(record, request, { ignoreMethod, ignoreSearch, ignoreVary }) {
  if (!ignoreMethod && request.method !== "GET") {
    return false;
  }
  const [one, other] = [record.request.url, request.url].map((address) => {
    const text = plain(address);
    return ignoreSearch ? text.replace(/\?.*$/, "") : text;
  });
  if (one !== other) {
    return false;
  }
  const vary = ignoreVary ? "" : (new Headers(record.init.headers).get("vary") ?? "");
  return vary
    .split(",")
    .map((name) => name.trim())
    .filter(Boolean)
    .every((name) => record.request.headers.get(name) === request.headers.get(name));
}

/** The records of CACHE for QUERY, or all of them. */
function select(cache, query, options) {
  const rules = dictionary(options, "parameter 2");
  if (query === undefined) {
    return cache.records;
  }
  const request = requestOf(query);
  return cache.records.filter((record) => fits(record, request, rules));
}

function check(request) {
  const { protocol } = new URL(request.url);
  if (!["http:", "https:", location.protocol].includes(protocol)) {
    refuse(`Request scheme '${protocol.slice(0, -1)}' is unsupported`);
  }
  if (request.method !== "GET") {
    refuse(`Request method '${request.method}' is unsupported`);
  }
}

async function record(request, response) {
  if (response.status === 206) {
    refuse("Partial response (status code 206) is unsupported");
  }
  if (
    (response.headers.get("vary") ?? "").split(",").some((name) => name.trim() === "*")
  ) {
    refuse("Vary header contains *");
  }
  if (response.bodyUsed || response.body?.locked) {
    refuse("Response body is already used");
  }
  const { status, statusText, headers, url, type } = response;
  const init = { status, statusText, headers: [...headers] };
  const bytes = response.body ? await response.arrayBuffer() : null;
  return { request, init, url, type, bytes };
}

function store(cache, item) {
  cache.records = cache.records.filter((other) => !fits(other, item.request, {}));
  cache.records.push(item);
}

class Cache {
  constructor() {
    refuse("Illegal constructor");
  }
  match(query, options) {
    return attempt(() => {
      const [found] = select(
        own(this, "cache"),
        query ?? refuse("A request is required."),
        options
      );
      return found && answer(found);
    });
  }
  matchAll(query, options) {
    return attempt(() => select(own(this, "cache"), query, options).map(answer));
  }
  add(query) {
    return this.addAll([query]);
  }
  addAll(queries) {
    return attempt(async () => {
      const cache = own(this, "cache");
      const requests = [...queries].map(requestOf);
      requests.forEach(check);
      const items = await Promise.all(
        requests.map(async (request) => {
          const response = await fetch(request.clone());
          if (!response.ok) {
            refuse("Request failed");
          }
          return record(request, response);
        })
      );
      items.forEach((item) => store(cache, item));
    });
  }
  put(query, response) {
    return attempt(async () => {
      const cache = own(this, "cache");
      const request = requestOf(query);
      check(request);
      if (!(response instanceof Response)) {
        refuse("parameter 2 is not of type 'Response'.");
      }
      store(cache, await record(request, response));
    });
  }
  delete(query, options) {
    return attempt(() => {
      const cache = own(this, "cache");
      const gone = select(cache, requestOf(query), options);
      cache.records = cache.records.filter((item) => !gone.includes(item));
      return gone.length > 0;
    });
  }
  keys(query, options) {
    return attempt(() =>
      select(own(this, "cache"), query, options).map(({ request }) => request.clone())
    );
  }
}

class CacheStorage {
  constructor() {
    refuse("Illegal constructor");
  }
  match(query, options) {
    return attempt(() => {
      const { stores } = storage(this);
      const { cacheName } = dictionary(options, "parameter 2");
      const request = requestOf(query);
      for (const [name, cache] of stores) {
        const [found] =
          cacheName === undefined || String(cacheName) === name
            ? select(cache, request, options)
            : [];
        if (found) {
          return answer(found);
        }
      }
      return undefined;
    });
  }
  has(name) {
    return attempt(() => storage(this).stores.has(String(name)));
  }
  open(name) {
    return attempt(() => {
      const { stores } = storage(this);
      const title = String(name);
      if (!stores.has(title)) {
        stores.set(title, { kind: "cache", records: [] });
      }
      const cache = stores.get(title);
      const handle = Object.create(Cache.prototype);
      states.set(handle, cache);
      return handle;
    });
  }
  delete(name) {
    return attempt(() => storage(this).stores.delete(String(name)));
  }
  keys() {
    return attempt(() => [...storage(this).stores.keys()]);
  }
}

function storage(object) {
  const state = own(object, "caches");
  if (host("opaque")) {
    throw new DOMException(
      "Cache storage is disabled in this context.",
      "SecurityError"
    );
  }
  return state;
}

const caches = make(CacheStorage, { kind: "caches", stores: new Map() });

return web({
  caches,
  Cache,
  CacheStorage
});
