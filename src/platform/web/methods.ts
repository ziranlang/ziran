// The methods that an image registers for its plain values (METHOD_DEFINE), as
// zx-runtime's methods.h keeps them. The browser's own values already have them, so
// a call only comes here for the methods of texts that make a RegExp, which has to be
// the image's. METHODS lists them for the functions that make parents.
type Method = (this: unknown, ...args: unknown[]) => unknown;
type Other = (receiver: unknown, args: unknown[], method: Method) => unknown;

interface Entry {
  name: string;
  core: number;
  other?: Other;
}

// The kind of values behind each block of 64 core numbers, tables from 256 on.
const BLOCK = 64;
const OWNERS = [8, 9, 2, 17, 32, 33, 34, 35, 36, 37];
const LISTS = 2 * BLOCK;
const VIEWS = 3 * BLOCK;
const VIEW_OF_BYTES = VIEWS + 42;
const TABLES = 4 * BLOCK;
const TABLE_SIZE = TABLES + 6;
const TABLE_FILL = TABLES + 14;
const BYTES = 51;
const FUNCTIONS = 3;
// The iterators over lists, texts, maps and sets.
const ITERATORS = 19;
const BUFFERS = 49;
// The classes with each operation of tables: maps 5, sets 10, both 3 or 15 with the
// weak ones, references 16 and registries 32.
const CLASSES = [5, 5, 10, 15, 15, 3, 3, 3, 3, 3, 3, 16, 32, 32];

// Numeric views share the operations of arrays that keep the length.
function viewShares(core: number) {
  return (
    core >= LISTS &&
    core <= LISTS + 37 &&
    ![18, 21, 22].includes(core - LISTS) &&
    (core < LISTS + 26 || core > LISTS + 31)
  );
}

export class Methods {
  private readonly entries = new Map<string, Entry>();

  define(args: unknown[]) {
    if (args.length === 1 && typeof args[0] === "string") {
      this.list(args[0]);
      return;
    }
    for (let i = 0; i + 4 <= args.length; i += 4) {
      const [core, name, , other] = args.slice(i, i + 4);
      if (
        !Number.isInteger(core) ||
        (core as number) < 0 ||
        (core as number) >= TABLES + BLOCK ||
        typeof name !== "string"
      ) {
        throw Error(
          "METHOD_DEFINE takes a core number, a name, a length and a function"
        );
      }
      this.register(
        core as number,
        name,
        typeof other === "function" ? (other as Other) : undefined
      );
    }
  }

  // The image's functions for match, matchAll and search.
  *patterns(): Iterable<[string, Method]> {
    for (const name of ["match", "matchAll", "search"]) {
      const other = this.entries.get(`1 ${name}`)?.other;
      if (other) {
        const method = {
          [name](this: unknown, _pattern: unknown) {
            return other(this, [...arguments], method);
          }
        }[name] as Method;
        yield [name, method];
      }
    }
  }

  // Name, core number and a function of each method of a kind, whose values have the
  // parent OWN in this browser.
  of(kind: unknown, own: object | undefined | false) {
    if (typeof kind !== "number") {
      throw Error("METHODS takes a kind of value");
    }
    const found: unknown[] = [];
    if (own && kind > ITERATORS && kind <= ITERATORS + 4) {
      const open = {
        *open(this: Iterable<unknown>) {
          yield* this;
        }
      }.open;
      found.push("next", 0, (own as Iterator<unknown>).next, "open", 0, open);
    } else if (kind === FUNCTIONS) {
      const inherits = {
        inherits(this: Function, value: unknown) {
          return typeof this === "function" && value instanceof this;
        }
      }.inherits;
      found.push("inherits", 0, inherits);
    } else if (own && kind >= BUFFERS && kind < BUFFERS + 15) {
      const Own = own.constructor as new (...args: unknown[]) => object;
      found.push("construct", 0, class extends Own {});
    }
    for (const { name, core, other } of this.entries.values()) {
      const owner =
        core >= VIEW_OF_BYTES && core < TABLES
          ? BYTES
          : OWNERS[Math.floor(core / BLOCK)];
      if (owner !== kind) {
        continue;
      }
      const operation = core < TABLES ? core : TABLES + (core % BLOCK);
      const method = {
        [name](this: unknown, ...args: unknown[]) {
          if (own && name in own) {
            const found = Reflect.get(own, name, this) as Method;
            return operation === TABLE_SIZE ? found : Reflect.apply(found, this, args);
          }
          if (other) {
            return other(this, args, method);
          }
          throw new TypeError(`${name} is not available in this browser`);
        }
      }[name] as Method;
      found.push(name, operation, method);
    }
    return found;
  }

  private list(text: string) {
    for (let start = 0, i = 0; i < text.length; i++) {
      const core = text.charCodeAt(i);
      if (core >= 256) {
        if (!(text.charCodeAt(i + 1) >= 256) || i === start) {
          throw Error("METHOD_DEFINE has an incomplete list");
        }
        this.register(core - 256, text.slice(start, i));
        start = ++i + 1;
      }
    }
  }

  private register(core: number, name: string, other?: Other) {
    if (core < TABLES) {
      this.add(core, name, other);
      if (viewShares(core) && !this.entries.has(`3 ${name}`)) {
        this.add(core + BLOCK, name);
      }
    } else if (core !== TABLE_FILL) {
      const classes = CLASSES[core - TABLES];
      if (!classes) {
        throw Error("METHOD_DEFINE names an unknown core operation");
      }
      for (let i = 0; i < 6; i++) {
        if ((classes >> i) & 1) {
          this.add(core + i * BLOCK, name);
        }
      }
    }
  }

  private add(core: number, name: string, other?: Other) {
    const key = `${Math.floor(core / BLOCK)} ${name}`;
    const known = this.entries.get(key);
    this.entries.set(key, { name, core, other: other ?? known?.other });
  }
}
