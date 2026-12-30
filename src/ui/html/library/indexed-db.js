// Indexed Database API 3.0. Like localStorage here, the databases last as long as the
// session of the page. Each database runs its transactions on tasks of the page.
const copyOf = structuredClone;
const fail = (name, message) => new DOMException(message, name);

// ---- Keys

const rankOf = (key) =>
  typeof key === "number"
    ? 0
    : key instanceof Date
      ? 1
      : typeof key === "string"
        ? 2
        : key instanceof ArrayBuffer
          ? 3
          : 4;

/** A copy of VALUE as a key, or undefined when it is none. */
function toKey(value, seen = []) {
  if (typeof value === "number") {
    return Number.isNaN(value) ? undefined : value;
  }
  if (typeof value === "string") {
    return value;
  }
  if (value instanceof Date) {
    const time = Date.prototype.getTime.call(value);
    return Number.isNaN(time) ? undefined : new Date(time);
  }
  if (value instanceof ArrayBuffer) {
    return value.slice(0);
  }
  if (ArrayBuffer.isView(value)) {
    return value.buffer.slice(value.byteOffset, value.byteOffset + value.byteLength);
  }
  if (!Array.isArray(value) || seen.includes(value)) {
    return undefined;
  }
  const result = [];
  for (let i = 0; i < value.length; i++) {
    const item = Object.hasOwn(value, i)
      ? toKey(value[i], [...seen, value])
      : undefined;
    if (item === undefined) {
      return undefined;
    }
    result.push(item);
  }
  return result;
}

function needKey(value) {
  const key = toKey(value);
  if (key === undefined) {
    throw fail("DataError", "The parameter is not a valid key.");
  }
  return key;
}

const order = (a, b) => (a < b ? -1 : a > b ? 1 : 0);

function listOrder(a, b, compareItems) {
  const length = Math.min(a.length, b.length);
  for (let i = 0; i < length; i++) {
    const result = compareItems(a[i], b[i]);
    if (result) {
      return result;
    }
  }
  return order(a.length, b.length);
}

function compare(a, b) {
  const rank = rankOf(a);
  const other = rankOf(b);
  if (rank !== other) {
    return order(rank, other);
  }
  if (rank === 1) {
    return order(a.getTime(), b.getTime());
  }
  if (rank === 3) {
    return listOrder(new Uint8Array(a), new Uint8Array(b), order);
  }
  return rank === 4 ? listOrder(a, b, compare) : order(a, b);
}

class IDBKeyRange {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  static only(value) {
    const key = needKey(value);
    return rangeOf(key, key, false, false);
  }
  static lowerBound(lower, open = false) {
    return rangeOf(needKey(lower), undefined, Boolean(open), true);
  }
  static upperBound(upper, open = false) {
    return rangeOf(undefined, needKey(upper), true, Boolean(open));
  }
  static bound(lower, upper, lowerOpen = false, upperOpen = false) {
    const from = needKey(lower);
    const to = needKey(upper);
    const result = compare(from, to);
    if (result > 0 || (result === 0 && (lowerOpen || upperOpen))) {
      throw fail("DataError", "The lower key is greater than the upper key.");
    }
    return rangeOf(from, to, Boolean(lowerOpen), Boolean(upperOpen));
  }
  get lower() {
    return copyOf(own(this, "range").lower);
  }
  get upper() {
    return copyOf(own(this, "range").upper);
  }
  get lowerOpen() {
    return own(this, "range").lowerOpen;
  }
  get upperOpen() {
    return own(this, "range").upperOpen;
  }
  includes(value) {
    return within(own(this, "range"), needKey(value));
  }
}

const rangeOf = (lower, upper, lowerOpen, upperOpen) =>
  make(IDBKeyRange, { kind: "range", lower, upper, lowerOpen, upperOpen });

const everything = { kind: "range", lowerOpen: true, upperOpen: true };

const above = (range, key) => {
  const result = range.lower === undefined ? 1 : compare(key, range.lower);
  return result > 0 || (result === 0 && !range.lowerOpen);
};
const below = (range, key) => {
  const result = range.upper === undefined ? -1 : compare(key, range.upper);
  return result < 0 || (result === 0 && !range.upperOpen);
};
const within = (range, key) => above(range, key) && below(range, key);

/** The range that the argument QUERY of a method stands for. */
function queryRange(query, required) {
  if (states.get(query)?.kind === "range") {
    return states.get(query);
  }
  if (query === undefined || query === null) {
    if (required) {
      throw fail("DataError", "No key or key range specified.");
    }
    return everything;
  }
  const key = needKey(query);
  return { kind: "range", lower: key, upper: key, lowerOpen: false, upperOpen: false };
}

// ---- Key paths

const PATH =
  /^[\p{ID_Start}$_][\p{ID_Continue}$\u200c\u200d]*(\.[\p{ID_Start}$_][\p{ID_Continue}$\u200c\u200d]*)*$/u;

/** The key path of a store or an index as this file keeps it. */
function keyPathOf(value) {
  const path = Array.isArray(value) ? value.map(String) : String(value);
  const parts = Array.isArray(path) ? path : [path];
  if (!parts.length || parts.some((part) => part !== "" && !PATH.test(part))) {
    throw fail("SyntaxError", "The keyPath argument contains an invalid key path.");
  }
  return path;
}

/** What PATH finds in VALUE, or undefined. */
function follow(value, path) {
  if (Array.isArray(path)) {
    const result = [];
    for (const part of path) {
      const item = follow(value, part);
      if (item === undefined) {
        return undefined;
      }
      result.push(item);
    }
    return result;
  }
  if (path === "") {
    return value;
  }
  let result = value;
  for (const name of path.split(".")) {
    if (typeof result === "string" && name === "length") {
      result = result.length;
    } else if (
      result instanceof Blob &&
      ["size", "type", "name", "lastModified"].includes(name)
    ) {
      result = result[name];
    } else if (
      result !== null &&
      typeof result === "object" &&
      Object.hasOwn(result, name)
    ) {
      result = result[name];
    } else {
      return undefined;
    }
  }
  return result;
}

/** Whether a generated key fits into VALUE at PATH. */
function mayInject(value, path) {
  let at = value;
  for (const name of path.split(".")) {
    if (at === null || typeof at !== "object") {
      return false;
    }
    if (!Object.hasOwn(at, name)) {
      return true;
    }
    at = at[name];
  }
  return true;
}

function inject(value, path, key) {
  const names = path.split(".");
  const last = names.pop();
  let at = value;
  for (const name of names) {
    if (!Object.hasOwn(at, name)) {
      at[name] = {};
    }
    at = at[name];
  }
  at[last] = key;
}

// ---- Records, in the order of their keys

/** The place of the first record in LIST that BEFORE is false for. */
function search(list, before) {
  let low = 0;
  let high = list.length;
  while (low < high) {
    const middle = (low + high) >> 1;
    if (before(list[middle])) {
      low = middle + 1;
    } else {
      high = middle;
    }
  }
  return low;
}

const place = (list, key, primary) =>
  search(list, (record) => {
    const result = compare(record.key, key);
    return (
      result < 0 ||
      (!result && primary !== undefined && compare(record.primary, primary) < 0)
    );
  });

/** The records of LIST in RANGE. */
function select(list, range) {
  const from = search(list, (record) => !above(range, record.key));
  const to = search(list, (record) => below(range, record.key));
  return list.slice(from, Math.max(from, to));
}

/** Changes LIST and lets the transaction TX change it back. */
function insert(tx, list, record) {
  list.splice(place(list, record.key, record.primary), 0, record);
  tx.undo.push(() => list.splice(list.indexOf(record), 1));
}

function remove(tx, list, record) {
  const at = list.indexOf(record);
  list.splice(at, 1);
  tx.undo.push(() => list.splice(at, 0, record));
}

function indexKeys(index, value) {
  const found = follow(value, index.keyPath);
  if (index.multiEntry && Array.isArray(found)) {
    const keys = [];
    for (const item of found) {
      const key = toKey(item);
      if (key !== undefined && !keys.some((other) => !compare(other, key))) {
        keys.push(key);
      }
    }
    return keys;
  }
  const key = toKey(found);
  return key === undefined ? [] : [key];
}

const holds = (index, key) => {
  const at = place(index.records, key);
  return at < index.records.length && !compare(index.records[at].key, key);
};

function dropRecord(tx, store, record) {
  remove(tx, store.records, record);
  for (const index of store.indexes.values()) {
    for (const entry of index.records.filter((item) => item.source === record)) {
      remove(tx, index.records, entry);
    }
  }
}

function deleteRange(tx, store, range) {
  for (const record of select(store.records, range)) {
    dropRecord(tx, store, record);
  }
}

const LIMIT = 2 ** 53;

function putRecord(tx, store, value, given, replace) {
  let key = given;
  if (store.autoIncrement) {
    const before = store.next;
    if (key === undefined) {
      if (store.next > LIMIT) {
        throw fail("ConstraintError", "The key generator has reached its maximum.");
      }
      key = store.next++;
      if (store.keyPath !== null) {
        inject(value, store.keyPath, key);
      }
    } else if (typeof key === "number" && key >= store.next) {
      store.next = Math.min(Math.floor(key), LIMIT) + 1;
    }
    tx.undo.push(() => (store.next = before));
  }
  const at = place(store.records, key);
  const old = store.records[at];
  const same = old && !compare(old.key, key) ? old : undefined;
  if (same && !replace) {
    throw fail("ConstraintError", "Key already exists in the object store.");
  }
  const entries = [];
  for (const index of store.indexes.values()) {
    for (const entry of indexKeys(index, value)) {
      if (
        index.unique &&
        select(index.records, { lower: entry, upper: entry }).some(
          (item) => item.source !== same
        )
      ) {
        throw fail(
          "ConstraintError",
          `Unable to add key to index '${index.name}': at least one key does not satisfy ` +
            "the uniqueness requirements."
        );
      }
      entries.push([index, entry]);
    }
  }
  if (same) {
    dropRecord(tx, store, same);
  }
  const record = { key, primary: key, value };
  insert(tx, store.records, record);
  for (const [index, entry] of entries) {
    insert(tx, index.records, { key: entry, primary: key, source: record });
  }
  return key;
}

const valueOf = (record) => copyOf((record.source ?? record).value);

// ---- Requests

class IDBRequest extends Hidden {
  get result() {
    return settledRequest(this).result;
  }
  get error() {
    return settledRequest(this).error;
  }
  get source() {
    return own(this, "request").source ?? null;
  }
  get transaction() {
    return own(this, "request").tx?.self ?? null;
  }
  get readyState() {
    return own(this, "request").done ? "done" : "pending";
  }
}
handlers(IDBRequest, "success", "error");

class IDBOpenDBRequest extends IDBRequest {}
handlers(IDBOpenDBRequest, "blocked", "upgradeneeded");

function settledRequest(object) {
  const request = own(object, "request");
  if (!request.done) {
    throw fail("InvalidStateError", "The request has not finished.");
  }
  return request;
}

function settle(request, error, result) {
  request.done = true;
  request.error = error ?? null;
  request.result = result;
}

/** Tells REQUEST that it failed. The transaction ends unless a listener prevents it. */
function failRequest(request) {
  const event = new Event("error", { bubbles: true, cancelable: true });
  const { tx } = request;
  return dispatch(request.self, event, ...(tx ? [tx.self, tx.db.self] : []));
}

/** Runs ACTION on the data when the earlier requests of TX are done. */
function ask(tx, source, action, again) {
  needActive(tx);
  let request = again;
  if (request) {
    request.done = false;
  } else {
    request = { kind: "request", source, tx, done: false };
    create(IDBRequest, request);
  }
  tx.requests.push({ request, action });
  pump(tx.database);
  return request.self;
}

// ---- Transactions

class IDBTransaction extends Hidden {
  get objectStoreNames() {
    const tx = own(this, "transaction");
    return names(tx.upgrade ? tx.db.stores.keys() : tx.scope);
  }
  get mode() {
    return own(this, "transaction").mode;
  }
  get durability() {
    return own(this, "transaction").durability;
  }
  get db() {
    return own(this, "transaction").db.self;
  }
  get error() {
    return own(this, "transaction").error;
  }
  objectStore(name) {
    const tx = own(this, "transaction");
    if (tx.finished) {
      throw fail("InvalidStateError", "The transaction has finished.");
    }
    const store = tx.db.stores.get(String(name));
    if (!store || !(tx.upgrade || tx.scope.includes(store.name))) {
      throw fail("NotFoundError", "The specified object store was not found.");
    }
    return storeHandle(tx, store);
  }
  commit() {
    const tx = own(this, "transaction");
    needActive(tx);
    tx.active = false;
    tx.committing = true;
    pump(tx.database);
  }
  abort() {
    const tx = own(this, "transaction");
    if (tx.finished || tx.committing) {
      throw fail("InvalidStateError", "The transaction has finished.");
    }
    abort(tx, null);
  }
}
handlers(IDBTransaction, "abort", "complete", "error");

function needActive(tx) {
  if (tx.finished || tx.committing || !tx.active) {
    throw fail("TransactionInactiveError", "The transaction is not active.");
  }
}

function needWritable(tx) {
  if (tx.mode === "readonly") {
    throw fail("ReadOnlyError", "The transaction is read-only.");
  }
}

function newTransaction(db, scope, mode, durability) {
  const tx = {
    kind: "transaction",
    db,
    database: db.database,
    scope,
    mode,
    durability,
    upgrade: mode === "versionchange",
    error: null,
    active: true,
    requests: [],
    undo: [],
    handles: new Map()
  };
  create(IDBTransaction, tx);
  db.database.transactions.push(tx);
  rest(tx);
  return tx;
}

/** TX takes requests until the current task and its promises are done. */
function rest(tx) {
  task(() => {
    tx.active = false;
    tx.rested = true;
    pump(tx.database);
  });
}

const overlaps = (a, b) =>
  a.upgrade || b.upgrade || a.scope.some((name) => b.scope.includes(name));

/** Starts what the transactions of DATABASE can do now. */
function pump(database) {
  database.transactions.forEach((tx, at) => {
    const free = database.transactions
      .slice(0, at)
      .every(
        (other) =>
          (tx.mode === "readonly" && other.mode === "readonly") || !overlaps(tx, other)
      );
    if (!free || tx.running || tx.finished) {
      return;
    }
    if (tx.requests.length) {
      tx.running = true;
      task(() => step(tx));
    } else if (tx.committing || (tx.rested && !tx.active)) {
      tx.running = tx.committing = true;
      task(() => complete(tx));
    }
  });
}

function step(tx) {
  if (tx.finished) {
    return;
  }
  const { request, action } = tx.requests.shift();
  const mark = tx.undo.length;
  try {
    settle(request, undefined, action());
  } catch (error) {
    undo(tx, mark);
    settle(request, error);
  }
  tx.active = !tx.committing;
  if (!request.error) {
    dispatch(request.self, new Event("success"));
  } else if (failRequest(request) && !tx.finished) {
    abort(tx, request.error);
  }
  task(() => {
    tx.active = tx.running = false;
    pump(tx.database);
  });
}

function undo(tx, mark = 0) {
  while (tx.undo.length > mark) {
    tx.undo.pop()();
  }
}

/** Takes TX out of its database, where it kept others waiting. */
function finish(tx) {
  tx.finished = true;
  tx.active = false;
  const { transactions } = tx.database;
  transactions.splice(transactions.indexOf(tx), 1);
}

function complete(tx) {
  if (tx.finished) {
    return;
  }
  finish(tx);
  dispatch(tx.self, new Event("complete"));
  ended(tx);
}

function abort(tx, error) {
  undo(tx);
  tx.error = error;
  finish(tx);
  const waiting = tx.requests.splice(0);
  task(() => {
    for (const { request } of waiting) {
      settle(request, fail("AbortError", "The transaction was aborted."));
      failRequest(request);
    }
    dispatch(tx.self, new Event("abort", { bubbles: true }), tx.db.self);
    ended(tx);
  });
}

function ended(tx) {
  tx.after?.();
  release(tx.db);
  pump(tx.database);
}

// ---- Object stores and indexes

const listProto = Object.create(DOMStringList.prototype, {
  length: { get: () => 0, configurable: true },
  item: { value: undefined, writable: true },
  contains: { value: undefined, writable: true }
});

/** A DOMStringList of NAMES in order. */
function names(values) {
  const list = [...values].sort();
  const result = Object.create(listProto);
  list.forEach((name, i) =>
    Object.defineProperty(result, i, { value: name, enumerable: true })
  );
  return Object.defineProperties(result, {
    length: { value: list.length },
    item: { value: (at) => list[at >>> 0] ?? null },
    contains: { value: (name) => list.includes(String(name)) },
    [Symbol.iterator]: { value: () => list.values() }
  });
}

function storeHandle(tx, store) {
  if (!tx.handles.has(store)) {
    tx.handles.set(
      store,
      make(IDBObjectStore, { kind: "store", tx, store, handles: new Map() })
    );
  }
  return tx.handles.get(store);
}

/** The state of the store or index OBJECT, which has to exist in its transaction. */
function source(object, kind) {
  const state = own(object, kind);
  const { tx, store } = kind === "store" ? state : state.parent;
  if (store.deleted || (kind === "index" && state.index.deleted)) {
    throw fail("InvalidStateError", "The object store or index has been deleted.");
  }
  return {
    state,
    tx,
    store,
    index: state.index,
    records: (state.index ?? store).records
  };
}

function needUpgrade({ tx }) {
  if (!tx.upgrade) {
    throw fail(
      "InvalidStateError",
      "The database is not running a version change transaction."
    );
  }
  needActive(tx);
}

/** The arguments of getAll and getAllKeys. */
function manyOf(query, count) {
  let options = { query, count };
  if (
    query !== null &&
    typeof query === "object" &&
    !states.has(query) &&
    toKey(query) === undefined &&
    !(query instanceof Date) &&
    !Array.isArray(query)
  ) {
    options = query;
  }
  const range = queryRange(options.query);
  const limit = options.count === undefined ? 0 : unsigned(options.count, 2 ** 32 - 1);
  const direction = directionOf(options.direction);
  return (records) => {
    let found = select(records, range);
    if (direction.endsWith("unique")) {
      found = found.filter((record, i) => !i || compare(found[i - 1].key, record.key));
    }
    if (direction.startsWith("prev")) {
      found.reverse();
    }
    return limit ? found.slice(0, limit) : found;
  };
}

function unsigned(value, limit) {
  const number = Math.trunc(Number(value));
  if (!Number.isFinite(number) || number < 0 || number > limit) {
    throw new TypeError("The value is outside of the range of the parameter.");
  }
  return number;
}

function directionOf(value = "next") {
  const direction = String(value);
  if (!["next", "nextunique", "prev", "prevunique"].includes(direction)) {
    throw new TypeError(
      `The provided value '${direction}' is not a valid enum value of type IDBCursorDirection.`
    );
  }
  return direction;
}

/** The methods that stores and indexes share. KIND says which of them CLASS is. */
function readers(Class, kind) {
  const reader = (name, required, action) => {
    const method = {
      [name](query, count) {
        const at = source(this, kind);
        needActive(at.tx);
        if (required && !arguments.length) {
          throw new TypeError(`Failed to execute '${name}': 1 argument required.`);
        }
        return ask(at.tx, this, action(at, query, count));
      }
    }[name];
    Object.defineProperty(method, "length", { value: required ? 1 : 0 });
    Object.defineProperty(Class.prototype, name, {
      value: method,
      writable: true,
      configurable: true
    });
  };
  const first = (give) => (at, query) => {
    const range = queryRange(query, true);
    return () => {
      const [record] = select(at.records, range);
      return record && give(record);
    };
  };
  const all = (give) => (at, query, count) => {
    const choose = manyOf(query, count);
    return () => choose(at.records).map(give);
  };
  reader("get", true, first(valueOf));
  reader(
    "getKey",
    true,
    first((record) => copyOf(record.primary))
  );
  reader("getAll", false, all(valueOf));
  reader(
    "getAllKeys",
    false,
    all((record) => copyOf(record.primary))
  );
  reader(
    "getAllRecords",
    false,
    all((record) =>
      make(IDBRecord, {
        kind: "record",
        key: copyOf(record.key),
        primaryKey: copyOf(record.primary),
        value: valueOf(record)
      })
    )
  );
  reader("count", false, (at, query) => {
    const range = queryRange(query);
    return () => select(at.records, range).length;
  });
}

class IDBRecord {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get key() {
    return own(this, "record").key;
  }
  get primaryKey() {
    return own(this, "record").primaryKey;
  }
  get value() {
    return own(this, "record").value;
  }
}

function put(object, value, key, replace) {
  const { tx, store } = source(object, "store");
  needActive(tx);
  needWritable(tx);
  if (store.keyPath !== null && key !== undefined) {
    throw fail(
      "DataError",
      "The object store uses in-line keys and the key parameter was provided."
    );
  }
  if (store.keyPath === null && !store.autoIncrement && key === undefined) {
    throw fail(
      "DataError",
      "The object store uses out-of-line keys and has no key generator and the key parameter was not provided."
    );
  }
  let primary = key === undefined ? undefined : needKey(key);
  tx.active = false; /* A getter in the value cannot use the transaction. */
  let copy;
  try {
    copy = copyOf(value);
  } finally {
    tx.active = true;
  }
  if (store.keyPath !== null) {
    const found = follow(copy, store.keyPath);
    if (found !== undefined) {
      primary = needKey(found);
    } else if (!store.autoIncrement || !mayInject(copy, store.keyPath)) {
      throw fail(
        "DataError",
        "Evaluating the object store's key path did not yield a value."
      );
    }
  }
  return ask(tx, object, () => copyOf(putRecord(tx, store, copy, primary, replace)));
}

/** The new name of a store or an index, which has to be free in OTHERS. */
function rename(tx, item, others, value) {
  const name = String(value);
  if (name === item.name) {
    return;
  }
  if (others.has(name)) {
    throw fail("ConstraintError", "The name is already in use.");
  }
  const old = item.name;
  const move = (from, to) => {
    others.delete(from);
    others.set(to, item);
    item.name = to;
  };
  move(old, name);
  tx.undo.push(() => move(name, old));
}

class IDBObjectStore {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get name() {
    return own(this, "store").store.name;
  }
  set name(value) {
    const at = source(this, "store");
    needUpgrade(at);
    rename(at.tx, at.store, at.tx.db.stores, value);
  }
  get keyPath() {
    return own(this, "store").store.keyPath;
  }
  get indexNames() {
    return names(own(this, "store").store.indexes.keys());
  }
  get transaction() {
    return own(this, "store").tx.self;
  }
  get autoIncrement() {
    return own(this, "store").store.autoIncrement;
  }
  put(value, key) {
    return put(this, value, key, true);
  }
  add(value, key) {
    return put(this, value, key, false);
  }
  delete(query) {
    const { tx, store } = source(this, "store");
    needActive(tx);
    needWritable(tx);
    const range = queryRange(query, true);
    return ask(tx, this, () => deleteRange(tx, store, range));
  }
  clear() {
    const { tx, store } = source(this, "store");
    needActive(tx);
    needWritable(tx);
    return ask(tx, this, () => {
      for (const item of [store, ...store.indexes.values()]) {
        const { records } = item;
        const old = records.splice(0);
        tx.undo.push(() => records.push(...old));
      }
    });
  }
  openCursor(query, direction) {
    return openCursor(this, "store", IDBCursorWithValue, query, direction);
  }
  openKeyCursor(query, direction) {
    return openCursor(this, "store", IDBCursor, query, direction);
  }
  index(name) {
    const state = own(this, "store");
    if (state.tx.finished || state.store.deleted) {
      throw fail(
        "InvalidStateError",
        "The transaction or the object store has finished."
      );
    }
    const index = state.store.indexes.get(String(name));
    if (!index) {
      throw fail("NotFoundError", "The specified index was not found.");
    }
    return indexHandle(state, index);
  }
  createIndex(name, keyPath, options) {
    const at = source(this, "store");
    const { state, tx, store } = at;
    const { multiEntry, unique } = dictionary(options, "parameter 3");
    needUpgrade(at);
    const title = String(name);
    if (store.indexes.has(title)) {
      throw fail("ConstraintError", "An index with the specified name already exists.");
    }
    const path = keyPathOf(keyPath);
    if (Array.isArray(path) && multiEntry) {
      throw fail(
        "InvalidAccessError",
        "An index with several key paths cannot be multiEntry."
      );
    }
    const index = {
      name: title,
      keyPath: path,
      unique: Boolean(unique),
      multiEntry: Boolean(multiEntry),
      records: []
    };
    for (const record of store.records) {
      for (const key of indexKeys(index, record.value)) {
        if (index.unique && holds(index, key)) {
          abort(
            tx,
            fail(
              "ConstraintError",
              `The values do not fit the unique index '${title}'.`
            )
          );
          return indexHandle(state, index);
        }
        const entry = { key, primary: record.key, source: record };
        index.records.splice(place(index.records, key, record.key), 0, entry);
      }
    }
    store.indexes.set(title, index);
    tx.undo.push(() => {
      store.indexes.delete(index.name);
      index.deleted = true;
    });
    return indexHandle(state, index);
  }
  deleteIndex(name) {
    const at = source(this, "store");
    needUpgrade(at);
    const { indexes } = at.store;
    const index = indexes.get(String(name));
    if (!index) {
      throw fail("NotFoundError", "The specified index was not found.");
    }
    drop(at.tx, indexes, index);
  }
}
readers(IDBObjectStore, "store");

/** Takes ITEM, a store or an index, out of the map ITEMS. */
function drop(tx, items, item) {
  items.delete(item.name);
  item.deleted = true;
  tx.undo.push(() => {
    items.set(item.name, item);
    item.deleted = false;
  });
}

function indexHandle(parent, index) {
  if (!parent.handles.has(index)) {
    parent.handles.set(index, make(IDBIndex, { kind: "index", parent, index }));
  }
  return parent.handles.get(index);
}

class IDBIndex {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get name() {
    return own(this, "index").index.name;
  }
  set name(value) {
    const at = source(this, "index");
    needUpgrade(at);
    rename(at.tx, at.index, at.store.indexes, value);
  }
  get objectStore() {
    return own(this, "index").parent.self;
  }
  get keyPath() {
    return own(this, "index").index.keyPath;
  }
  get multiEntry() {
    return own(this, "index").index.multiEntry;
  }
  get unique() {
    return own(this, "index").index.unique;
  }
  openCursor(query, direction) {
    return openCursor(this, "index", IDBCursorWithValue, query, direction);
  }
  openKeyCursor(query, direction) {
    return openCursor(this, "index", IDBCursor, query, direction);
  }
}
readers(IDBIndex, "index");

// ---- Cursors

function openCursor(object, kind, Class, query, direction) {
  const at = source(object, kind);
  const way = directionOf(direction);
  needActive(at.tx);
  const range = queryRange(query);
  const cursor = {
    kind: "cursor",
    source: object,
    sourceKind: kind,
    range,
    direction: way,
    forward: way.startsWith("next"),
    unique: way.endsWith("unique"),
    withValue: Class === IDBCursorWithValue
  };
  make(Class, cursor);
  const request = ask(at.tx, object, () => advance(cursor, at.records));
  cursor.request = states.get(request);
  return request;
}

/** Moves CURSOR over COUNT records, to KEY and PRIMARY if they are given. */
function advance(cursor, records, count = 1, key, primary) {
  const sign = cursor.forward ? 1 : -1;
  for (let i = 0; i < count; i++) {
    const last = cursor.position;
    const fits = (record) => {
      const step = last && sign * compare(record.key, last.key);
      return (
        within(cursor.range, record.key) &&
        (key === undefined ||
          (sign * compare(record.key, key) >= 0 &&
            (primary === undefined ||
              compare(record.key, key) !== 0 ||
              sign * compare(record.primary, primary) >= 0))) &&
        (!last ||
          step > 0 ||
          (step === 0 &&
            !cursor.unique &&
            sign * compare(record.primary, last.primary) > 0))
      );
    };
    let found = cursor.forward ? records.find(fits) : records.findLast(fits);
    if (found && !cursor.forward && cursor.unique) {
      /* A unique cursor shows the first of the records with one key. */
      found = records[place(records, found.key)];
    }
    if (!found) {
      cursor.key = cursor.primaryKey = cursor.value = undefined;
      return null;
    }
    cursor.position = found;
  }
  const { position } = cursor;
  cursor.key = copyOf(position.key);
  cursor.primaryKey = copyOf(position.primary);
  cursor.value = cursor.withValue ? valueOf(position) : undefined;
  cursor.ready = true;
  return cursor.self;
}

/** The state of a cursor that can move on. */
function moving(object) {
  const cursor = own(object, "cursor");
  const at = source(cursor.source, cursor.sourceKind);
  needActive(at.tx);
  if (!cursor.ready) {
    throw fail(
      "InvalidStateError",
      "The cursor is being iterated or has iterated past its end."
    );
  }
  return { cursor, at };
}

function move(cursor, at, ...where) {
  cursor.ready = false;
  ask(
    at.tx,
    cursor.source,
    () => advance(cursor, at.records, ...where),
    cursor.request
  );
}

/** The state of a cursor whose record can be changed. */
function changing(object) {
  const { cursor, at } = moving(object);
  needWritable(at.tx);
  if (!cursor.withValue) {
    throw fail("InvalidStateError", "The cursor is a key cursor.");
  }
  return { cursor, at };
}

class IDBCursor {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get source() {
    return own(this, "cursor").source;
  }
  get direction() {
    return own(this, "cursor").direction;
  }
  get key() {
    return own(this, "cursor").key;
  }
  get primaryKey() {
    return own(this, "cursor").primaryKey;
  }
  get request() {
    return own(this, "cursor").request.self;
  }
  advance(count) {
    const steps = unsigned(count, 2 ** 32 - 1);
    if (!steps) {
      throw new TypeError(
        "A count argument with value 0 (zero) was supplied, must be greater than 0."
      );
    }
    const { cursor, at } = moving(this);
    move(cursor, at, steps);
  }
  continue(key) {
    const { cursor, at } = moving(this);
    const target = key === undefined ? undefined : needKey(key);
    if (target !== undefined) {
      const step = compare(target, cursor.position.key);
      if (cursor.forward ? step <= 0 : step >= 0) {
        throw fail("DataError", "The parameter is not beyond this cursor's position.");
      }
    }
    move(cursor, at, 1, target);
  }
  continuePrimaryKey(key, primaryKey) {
    const { cursor, at } = moving(this);
    if (cursor.sourceKind !== "index" || cursor.unique) {
      throw fail(
        "InvalidAccessError",
        "The cursor's source or direction does not allow this."
      );
    }
    const target = needKey(key);
    const primary = needKey(primaryKey);
    const { position } = cursor;
    const step = compare(target, position.key) || compare(primary, position.primary);
    if (cursor.forward ? step <= 0 : step >= 0) {
      throw fail("DataError", "The parameters are not beyond this cursor's position.");
    }
    move(cursor, at, 1, target, primary);
  }
  update(value) {
    const { cursor, at } = changing(this);
    const { tx, store } = at;
    const copy = copyOf(value);
    const { primary } = cursor.position;
    if (store.keyPath !== null) {
      const key = toKey(follow(copy, store.keyPath));
      if (key === undefined || compare(key, primary)) {
        throw fail(
          "DataError",
          "The effective object store of this cursor uses in-line keys and evaluating the key path of the value parameter results in a different value than the cursor's effective key."
        );
      }
    }
    return ask(tx, this, () => copyOf(putRecord(tx, store, copy, primary, true)));
  }
  delete() {
    const { cursor, at } = changing(this);
    const { primary } = cursor.position;
    const range = { lower: primary, upper: primary };
    return ask(at.tx, this, () => deleteRange(at.tx, at.store, range));
  }
}

class IDBCursorWithValue extends IDBCursor {
  get value() {
    return own(this, "cursor").value;
  }
}

// ---- Databases

const databases = new Map();

class IDBDatabase extends Hidden {
  get name() {
    return own(this, "database").database.name;
  }
  get version() {
    return own(this, "database").version;
  }
  get objectStoreNames() {
    return names(own(this, "database").stores.keys());
  }
  transaction(storeNames, mode = "readonly", options) {
    const db = own(this, "database");
    const list =
      storeNames !== null &&
      typeof storeNames === "object" &&
      Symbol.iterator in storeNames
        ? [...storeNames].map(String)
        : [String(storeNames)];
    const kind = String(mode);
    if (!["readonly", "readwrite", "versionchange"].includes(kind)) {
      throw new TypeError(
        `The provided value '${kind}' is not a valid enum value of type IDBTransactionMode.`
      );
    }
    const { durability = "default" } = dictionary(options, "parameter 3");
    if (!["default", "strict", "relaxed"].includes(String(durability))) {
      throw new TypeError(
        `The provided value '${durability}' is not a valid durability.`
      );
    }
    if (db.upgrade && !db.upgrade.finished) {
      throw fail("InvalidStateError", "A version change transaction is running.");
    }
    if (db.closing) {
      throw fail("InvalidStateError", "The database connection is closing.");
    }
    const scope = [...new Set(list)].sort();
    if (scope.some((name) => !db.stores.has(name))) {
      throw fail("NotFoundError", "One of the specified object stores was not found.");
    }
    if (!scope.length) {
      throw fail("InvalidAccessError", "The storeNames parameter was empty.");
    }
    if (kind === "versionchange") {
      throw new TypeError(
        "The mode provided ('versionchange') is not one of 'readonly' or 'readwrite'."
      );
    }
    return newTransaction(db, scope, kind, String(durability)).self;
  }
  close() {
    close(own(this, "database"));
  }
  createObjectStore(name, options) {
    const db = own(this, "database");
    const title = String(name);
    const { autoIncrement = false, keyPath = null } = dictionary(
      options,
      "parameter 2"
    );
    const path = keyPath === null ? null : keyPathOf(keyPath);
    const tx = upgradeOf(db);
    if (db.stores.has(title)) {
      throw fail(
        "ConstraintError",
        "An object store with the specified name already exists."
      );
    }
    if (autoIncrement && (path === "" || Array.isArray(path))) {
      throw fail(
        "InvalidAccessError",
        "The autoIncrement option was set but the keyPath option was empty or an array."
      );
    }
    const store = {
      name: title,
      keyPath: path,
      autoIncrement: Boolean(autoIncrement),
      next: 1,
      records: [],
      indexes: new Map()
    };
    db.stores.set(title, store);
    tx.undo.push(() => {
      db.stores.delete(store.name);
      store.deleted = true;
    });
    return storeHandle(tx, store);
  }
  deleteObjectStore(name) {
    const db = own(this, "database");
    const tx = upgradeOf(db);
    const store = db.stores.get(String(name));
    if (!store) {
      throw fail("NotFoundError", "The specified object store was not found.");
    }
    drop(tx, db.stores, store);
  }
}
handlers(IDBDatabase, "abort", "close", "error", "versionchange");

function upgradeOf(db) {
  if (!db.upgrade || db.upgrade.finished) {
    throw fail(
      "InvalidStateError",
      "The database is not running a version change transaction."
    );
  }
  needActive(db.upgrade);
  return db.upgrade;
}

function close(db) {
  db.closing = true;
  release(db);
}

/** Lets the next request of a database go on when the closing connection DB is idle. */
function release(db) {
  const { database } = db;
  if (db.closing && !db.closed && !database.transactions.some((tx) => tx.db === db)) {
    db.closed = true;
    database.connections = database.connections.filter((other) => other !== db);
    if (!database.connections.length) {
      database.idle?.();
    }
  }
}

/** Runs ACTION when the earlier requests for the database NAME are done. */
function enqueue(name, request, action) {
  if (!databases.has(name)) {
    databases.set(name, {
      name,
      version: 0,
      stores: new Map(),
      connections: [],
      transactions: [],
      waiting: []
    });
  }
  const database = databases.get(name);
  const done = () => {
    database.waiting.shift();
    if (database.waiting.length) {
      task(database.waiting[0]);
    } else if (!database.version) {
      databases.delete(name);
    }
  };
  database.waiting.push(() => action(database, request, done));
  if (database.waiting.length === 1) {
    task(database.waiting[0]);
  }
}

/** Asks the other connections to close, and then runs ACTION. */
function alone(database, request, version, action) {
  const change = (type) =>
    new IDBVersionChangeEvent(type, {
      oldVersion: database.version,
      newVersion: version
    });
  for (const db of [...database.connections]) {
    if (!db.closing) {
      dispatch(db.self, change("versionchange"));
    }
  }
  const go = () => {
    database.idle = undefined;
    task(action);
  };
  task(() => {
    if (!database.connections.length) {
      action();
      return;
    }
    database.idle = go;
    dispatch(request.self, change("blocked"));
  });
}

function openDatabase(version, database, request, done) {
  const wanted = version ?? (database.version || 1);
  const refuse = (error) => {
    settle(request, error);
    request.tx = undefined;
    failRequest(request);
    done();
  };
  if (wanted < database.version) {
    const text = `The requested version (${wanted}) is less than the existing version (${database.version}).`;
    refuse(fail("VersionError", text));
    return;
  }
  const db = { kind: "database", database, version: wanted, stores: database.stores };
  const succeed = () => {
    settle(request, undefined, db.self);
    dispatch(request.self, new Event("success"));
    done();
  };
  if (wanted === database.version) {
    create(IDBDatabase, db);
    database.connections.push(db);
    succeed();
    return;
  }
  alone(database, request, wanted, () => {
    const old = database.version;
    create(IDBDatabase, db);
    database.connections.push(db);
    database.version = wanted;
    const tx = newTransaction(db, [], "versionchange", "default");
    db.upgrade = tx;
    tx.undo.push(() => {
      database.version = db.version = old;
    });
    request.tx = tx;
    settle(request, undefined, db.self);
    tx.after = () => {
      request.tx = undefined;
      if (
        tx.finished &&
        tx.error === null &&
        !db.closing &&
        database.version === wanted
      ) {
        task(succeed);
        return;
      }
      close(db);
      task(() => refuse(fail("AbortError", "The version change was aborted.")));
    };
    dispatch(
      request.self,
      new IDBVersionChangeEvent("upgradeneeded", {
        oldVersion: old,
        newVersion: wanted
      })
    );
  });
}

function deleteDatabase(database, request, done) {
  alone(database, request, null, () => {
    const { version } = database;
    database.version = 0;
    database.stores = new Map();
    settle(request, undefined, undefined);
    dispatch(
      request.self,
      new IDBVersionChangeEvent("success", { oldVersion: version, newVersion: null })
    );
    done();
  });
}

function needOrigin() {
  if (host("opaque")) {
    throw fail(
      "SecurityError",
      "Access to the IndexedDB API is denied in this context."
    );
  }
}

class IDBFactory {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  open(name, version) {
    own(this, "factory");
    const title = String(name);
    const wanted = version === undefined ? undefined : unsigned(version, LIMIT - 1);
    if (wanted === 0) {
      throw new TypeError("The version provided must not be 0.");
    }
    needOrigin();
    const request = { kind: "request" };
    enqueue(title, request, openDatabase.bind(undefined, wanted));
    return create(IDBOpenDBRequest, request);
  }
  deleteDatabase(name) {
    own(this, "factory");
    const title = String(name);
    needOrigin();
    const request = { kind: "request" };
    enqueue(title, request, deleteDatabase);
    return create(IDBOpenDBRequest, request);
  }
  databases() {
    return attempt(() => {
      own(this, "factory");
      needOrigin();
      return [...databases.values()]
        .filter(({ version }) => version)
        .map(({ name, version }) => ({ name, version }));
    });
  }
  cmp(first, second) {
    own(this, "factory");
    return compare(needKey(first), needKey(second));
  }
}

const indexedDB = make(IDBFactory, { kind: "factory" });

return web({
  indexedDB,
  IDBFactory,
  IDBDatabase,
  IDBTransaction,
  IDBObjectStore,
  IDBIndex,
  IDBCursor,
  IDBCursorWithValue,
  IDBKeyRange,
  IDBRecord,
  IDBRequest,
  IDBOpenDBRequest
});
