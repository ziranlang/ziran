// The files that belong to a page alone: the origin private file system of the File System
// standard, and navigator.storage. Like the other storage of a page they last as long as
// its session.
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};

/** A folder or a file: ENTRIES or BYTES, and where it is. */
const folder = (name, parent) => ({ name, parent, entries: new Map() });
const plain = (name, parent) => ({
  name,
  parent,
  bytes: new Uint8Array(),
  changed: Date.now()
});

const root = folder("", undefined);

const handleOf = (node) =>
  make(node.entries ? FileSystemDirectoryHandle : FileSystemFileHandle, {
    kind: "file",
    node
  });

/** The node of HANDLE. It has to be there still, unless GONE is true. */
function nodeOf(handle, gone = false) {
  const { node } = own(handle, "file");
  for (let at = node; at !== root && !gone; at = at.parent) {
    if (at.parent.entries.get(at.name) !== at) {
      wrong("NotFoundError", "A requested file or directory could not be found.");
    }
  }
  return node;
}

function checkName(value) {
  const name = String(value);
  if (!name || name === "." || name === ".." || /[/\\]/.test(name)) {
    refuse("Name is not allowed.");
  }
  return name;
}

class FileSystemHandle {
  constructor() {
    refuse("Illegal constructor");
  }
  get kind() {
    return own(this, "file").node.entries ? "directory" : "file";
  }
  get name() {
    return own(this, "file").node.name;
  }
  isSameEntry(other) {
    return attempt(() => own(this, "file").node === own(other, "file").node);
  }
  queryPermission() {
    return attempt(() => own(this, "file") && "granted");
  }
  requestPermission() {
    return attempt(() => own(this, "file") && "granted");
  }
  remove(options) {
    return attempt(() => {
      const node = nodeOf(this);
      if (node === root) {
        for (const child of [...root.entries.values()]) {
          drop(child, options);
        }
      } else {
        drop(node, options);
      }
    });
  }
}

function drop(node, options) {
  const { recursive = false } = dictionary(options, "options");
  if (node.entries?.size && !recursive) {
    wrong("InvalidModificationError", "The object can not be modified in this way.");
  }
  if (node.writers) {
    wrong("NoModificationAllowedError", "The file is being written.");
  }
  node.parent.entries.delete(node.name);
}

// ---- Folders

function child(handle, value, options, directory) {
  const { create: makes = false } = dictionary(options, "options");
  const name = checkName(value);
  const node = nodeOf(handle);
  const found = node.entries.get(name);
  if (found && Boolean(found.entries) !== directory) {
    wrong(
      "TypeMismatchError",
      "The path supplied exists, but was not an entry of requested type."
    );
  }
  if (!found && !makes) {
    wrong("NotFoundError", "A requested file or directory could not be found.");
  }
  if (found) {
    return handleOf(found);
  }
  const made = (directory ? folder : plain)(name, node);
  node.entries.set(name, made);
  return handleOf(made);
}

const AsyncIterators = Object.getPrototypeOf(
  Object.getPrototypeOf(async function* () {}.prototype)
);
const DirectoryIterator = Object.create(AsyncIterators, {
  next: {
    value: {
      next() {
        return attempt(() => {
          const state = own(this, "directory iterator");
          const step = state.nodes.next();
          return step.done ? step : { value: state.show(step.value), done: false };
        });
      }
    }.next,
    enumerable: true,
    configurable: true,
    writable: true
  },
  [Symbol.toStringTag]: {
    value: "FileSystemDirectoryHandle AsyncIterator",
    configurable: true
  }
});

function walk(handle, show) {
  const nodes = nodeOf(handle).entries.values();
  const iterator = Object.create(DirectoryIterator);
  states.set(iterator, { kind: "directory iterator", nodes, show });
  return iterator;
}

class FileSystemDirectoryHandle extends FileSystemHandle {
  getDirectoryHandle(name, options) {
    return attempt(() => child(this, name, options, true));
  }
  getFileHandle(name, options) {
    return attempt(() => child(this, name, options, false));
  }
  removeEntry(name, options) {
    return attempt(() => {
      const title = checkName(name);
      const node = nodeOf(this).entries.get(title);
      if (!node) {
        wrong("NotFoundError", "A requested file or directory could not be found.");
      }
      drop(node, options);
    });
  }
  resolve(other) {
    return attempt(() => {
      const top = own(this, "file").node;
      const path = [];
      for (let at = own(other, "file").node; at; at = at.parent) {
        if (at === top) {
          return path;
        }
        path.unshift(at.name);
      }
      return null;
    });
  }
  entries() {
    return walk(this, (node) => [node.name, handleOf(node)]);
  }
  keys() {
    return walk(this, ({ name }) => name);
  }
  values() {
    return walk(this, handleOf);
  }
}
Object.defineProperty(FileSystemDirectoryHandle.prototype, Symbol.asyncIterator, {
  value: FileSystemDirectoryHandle.prototype.entries,
  configurable: true,
  writable: true
});

// ---- Files

const TYPES = {
  css: "text/css",
  csv: "text/csv",
  gif: "image/gif",
  htm: "text/html",
  html: "text/html",
  jpeg: "image/jpeg",
  jpg: "image/jpeg",
  js: "text/javascript",
  json: "application/json",
  mjs: "text/javascript",
  pdf: "application/pdf",
  png: "image/png",
  svg: "image/svg+xml",
  txt: "text/plain",
  webp: "image/webp",
  xml: "text/xml"
};

function fileOf({ name, bytes, changed }) {
  const type = TYPES[name.split(".").pop().toLowerCase()] ?? "";
  return new File([bytes], name, { type, lastModified: changed });
}

class FileSystemFileHandle extends FileSystemHandle {
  getFile() {
    return attempt(() => fileOf(nodeOf(this)));
  }
  createWritable(options) {
    return attempt(() => {
      const { keepExistingData = false } = dictionary(options, "options");
      const node = nodeOf(this);
      return writer(node, keepExistingData ? node.bytes.slice() : new Uint8Array());
    });
  }
}

const resized = (bytes, size) => {
  const result = new Uint8Array(size);
  result.set(bytes.subarray(0, size));
  return result;
};

async function bytesOf(data) {
  if (data instanceof Blob) {
    return new Uint8Array(await data.arrayBuffer());
  }
  if (data instanceof ArrayBuffer) {
    return new Uint8Array(data.slice(0));
  }
  if (ArrayBuffer.isView(data)) {
    return new Uint8Array(data.buffer, data.byteOffset, data.byteLength).slice();
  }
  return new TextEncoder().encode(String(data));
}

const place = (value, what) => {
  const number = Number(value);
  return Number.isFinite(number) && number >= 0
    ? Math.trunc(number)
    : refuse(`Invalid ${what}.`);
};

/** The sink of a stream that writes to NODE. The file changes when the stream closes. */
function sink(node, first) {
  let bytes = first;
  let cursor = 0;
  const run = {
    async write({ data, position }) {
      if (data === undefined || data === null) {
        wrong("SyntaxError", "Invalid params passed. write requires a non-null data");
      }
      const given = await bytesOf(data);
      const at =
        position === undefined || position === null
          ? cursor
          : place(position, "position");
      if (at + given.length > bytes.length) {
        bytes = resized(bytes, at + given.length);
      }
      bytes.set(given, at);
      cursor = at + given.length;
    },
    seek({ position }) {
      if (position === undefined || position === null) {
        wrong(
          "SyntaxError",
          "Invalid params passed. seek requires a position argument"
        );
      }
      cursor = place(position, "position");
    },
    truncate({ size }) {
      if (size === undefined || size === null) {
        wrong(
          "SyntaxError",
          "Invalid params passed. truncate requires a size argument"
        );
      }
      bytes = resized(bytes, place(size, "size"));
      cursor = Math.min(cursor, bytes.length);
    }
  };
  const ends = () => {
    node.writers--;
  };
  return {
    async write(chunk) {
      const direct =
        typeof chunk !== "object" ||
        chunk === null ||
        chunk instanceof Blob ||
        chunk instanceof ArrayBuffer ||
        ArrayBuffer.isView(chunk);
      const params = direct ? { type: "write", data: chunk } : chunk;
      if (!Object.hasOwn(run, params.type)) {
        refuse(
          `The provided value '${params.type}' is not a valid enum value of type WriteCommandType.`
        );
      }
      await run[params.type](params);
    },
    close() {
      ends();
      node.bytes = bytes;
      node.changed = Date.now();
    },
    abort: ends
  };
}

class FileSystemWritableFileStream extends WritableStream {
  constructor(secret, node, bytes) {
    if (secret !== SECRET) {
      refuse("Illegal constructor");
    }
    super(sink(node, bytes));
    node.writers = (node.writers ?? 0) + 1;
  }
  write(data) {
    return through(this, (out) => out.write(data));
  }
  seek(position) {
    return through(this, (out) => out.write({ type: "seek", position }));
  }
  truncate(size) {
    return through(this, (out) => out.write({ type: "truncate", size }));
  }
}
const writer = (node, bytes) => new FileSystemWritableFileStream(SECRET, node, bytes);

function through(stream, action) {
  return attempt(() => {
    const out = stream.getWriter();
    const result = action(out);
    out.releaseLock();
    return result;
  });
}

// ---- The older entries, which give their results to callbacks

const entryClass = (title, Parent = Object) => {
  const Class = class extends Parent {
    constructor() {
      if (new.target) {
        refuse("Illegal constructor");
      }
    }
  };
  Object.defineProperty(Class.prototype, Symbol.toStringTag, {
    value: title,
    configurable: true
  });
  return Class;
};

/** Gives CLASS methods that answer through the callbacks among their last arguments. */
function answers(Class, count, methods) {
  for (const [name, method] of Object.entries(methods)) {
    const value = function (...args) {
      const [success, failure] = args.slice(count[name] ?? 0);
      attempt(() => method.apply(this, args)).then(
        (result) => typeof success === "function" && task(() => success(result)),
        (error) => typeof failure === "function" && task(() => failure(error))
      );
    };
    Object.defineProperty(value, "name", { value: name, configurable: true });
    Object.defineProperty(Class.prototype, name, {
      value,
      configurable: true,
      enumerable: true,
      writable: true
    });
  }
}

const Entry = entryClass("Entry");
const DirectoryEntry = entryClass("DirectoryEntry", Entry);
const FileEntry = entryClass("FileEntry", Entry);
const DirectoryReader = entryClass("DirectoryReader");
const DOMFileSystem = entryClass("DOMFileSystem");

const entryOf = (node, filesystem) =>
  make(node.entries ? DirectoryEntry : FileEntry, { kind: "entry", node, filesystem });
const pathOf = ({ name, parent }) =>
  parent ? `${pathOf(parent).replace(/\/$/, "")}/${name}` : "/";
const entry = (object) => own(object, "entry");

/** The node of an entry that is there still. */
function present(object) {
  const { node } = entry(object);
  for (let at = node; at !== root; at = at.parent) {
    if (at.parent.entries.get(at.name) !== at) {
      wrong("NotFoundError", "A requested file or directory could not be found.");
    }
  }
  return node;
}

for (const [name, read] of Object.entries({
  filesystem: ({ filesystem }) => filesystem,
  fullPath: ({ node }) => pathOf(node),
  isDirectory: ({ node }) => Boolean(node.entries),
  isFile: ({ node }) => !node.entries,
  name: ({ node }) => node.name
})) {
  Object.defineProperty(Entry.prototype, name, {
    get() {
      return read(entry(this));
    },
    configurable: true,
    enumerable: true
  });
}
readable(DOMFileSystem, "file system", "name", "root");

answers(
  Entry,
  {},
  {
    getMetadata() {
      const node = present(this);
      return {
        modificationTime: new Date(node.changed ?? 0),
        size: node.bytes?.length ?? 0
      };
    },
    getParent() {
      const { filesystem } = entry(this);
      return entryOf(present(this).parent ?? root, filesystem);
    },
    remove() {
      drop(present(this));
    }
  }
);

/** The node at PATH from the folder FROM. It makes the last part when FLAGS ask for it. */
function find(from, path, flags, directory) {
  const { create: makes = false, exclusive = false } = dictionary(flags, "flags");
  const text = String(path ?? "");
  let at = text.startsWith("/") ? root : from;
  const names = text.split("/").filter((name) => name && name !== ".");
  names.forEach((name, i) => {
    const last = i === names.length - 1;
    const next = name === ".." ? (at.parent ?? root) : at.entries?.get(name);
    if (next && last && makes && exclusive) {
      wrong("InvalidModificationError", "An element already exists there.");
    }
    if (!next && (!last || !makes || !at.entries)) {
      wrong("NotFoundError", "A requested file or directory could not be found.");
    }
    if (!next) {
      at.entries.set(name, (directory ? folder : plain)(name, at));
    }
    at = next ?? at.entries.get(name);
  });
  if (Boolean(at.entries) !== directory) {
    wrong(
      "TypeMismatchError",
      "The path supplied exists, but was not an entry of requested type."
    );
  }
  return at;
}

answers(
  DirectoryEntry,
  { getDirectory: 2, getFile: 2 },
  {
    getDirectory(path, flags) {
      return entryOf(find(present(this), path, flags, true), entry(this).filesystem);
    },
    getFile(path, flags) {
      return entryOf(find(present(this), path, flags, false), entry(this).filesystem);
    },
    removeRecursively() {
      drop(present(this), { recursive: true });
    }
  }
);
Object.defineProperty(DirectoryEntry.prototype, "createReader", {
  value: function createReader() {
    const { filesystem } = entry(this);
    return make(DirectoryReader, {
      kind: "reader",
      folder: this,
      filesystem,
      done: false
    });
  },
  configurable: true,
  enumerable: true,
  writable: true
});
answers(
  DirectoryReader,
  {},
  {
    readEntries() {
      const reader = own(this, "reader");
      const nodes = reader.done ? [] : [...present(reader.folder).entries.values()];
      reader.done = true;
      return nodes.map((node) => entryOf(node, reader.filesystem));
    }
  }
);
answers(
  FileEntry,
  {},
  {
    file() {
      return fileOf(present(this));
    }
  }
);

/** Chromium's way to the private files of a page, for programs that use it. */
function webkitRequestFileSystem(type, size, success, failure) {
  void [type, size];
  task(() => {
    if (host("opaque")) {
      failure?.(new DOMException("The page may not keep data.", "SecurityError"));
      return;
    }
    const filesystem = make(DOMFileSystem, { kind: "file system", name: "Temporary" });
    states.get(filesystem).root = entryOf(root, filesystem);
    success(filesystem);
  });
}

// ---- The storage of the page

const sizeOf = (node) =>
  node.entries
    ? [...node.entries.values()].reduce((sum, at) => sum + sizeOf(at), 0)
    : node.bytes.length;

const QUOTA = 2 ** 30;

const allowed = (storage) => {
  own(storage, "storage manager");
  if (host("opaque")) {
    refuse("The page may not keep data.");
  }
};

class StorageManager {
  constructor() {
    refuse("Illegal constructor");
  }
  estimate() {
    return attempt(() => {
      allowed(this);
      return { quota: QUOTA, usage: sizeOf(root), usageDetails: {} };
    });
  }
  persist() {
    return attempt(() => {
      allowed(this);
      return false;
    });
  }
  persisted() {
    return attempt(() => {
      allowed(this);
      return false;
    });
  }
  getDirectory() {
    return attempt(() => {
      own(this, "storage manager");
      if (host("opaque")) {
        wrong("SecurityError", "The page may not keep data.");
      }
      return handleOf(root);
    });
  }
}

return web({
  webkitRequestFileSystem,
  _storage: make(StorageManager, { kind: "storage manager" }),
  FileSystemDirectoryHandle,
  FileSystemFileHandle,
  FileSystemHandle,
  FileSystemWritableFileStream,
  StorageManager
});
