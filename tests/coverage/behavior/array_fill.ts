import { print } from "ziran";

function show(value: any) {
  print(JSON.stringify(value));
}

function rejected(action: () => void) {
  try {
    action();
    return "accepted";
  } catch (error: any) {
    return error.name;
  }
}

export function main() {
  for (const length of [0, 1, 8, 64, 1024]) {
    const values = new Array(length);
    const result = values.fill(3);
    show([length, result === values, values.every((x: number) => x === 3)]);
  }
  const values = [0, 1, 2, 3, 4];
  values.fill(9, -4, -1);
  show(values);
  show(values.fill(7, 4, 2));
  show([].fill(5));
  const shared = { value: 1 };
  const aliases = ([null, null] as any[]).fill(shared);
  shared.value = 4;
  show([aliases[0] === shared, aliases[1].value]);
  const numbers = [1, 2, 3].fill(-0);
  show(numbers.map((x) => Object.is(x, -0)));
  numbers.fill(NaN, 1);
  show(numbers.map(Number.isNaN));

  const frozen: any = Object.freeze([1, 2]);
  show([rejected(() => frozen.fill(9)), frozen]);
  const sealed = Object.seal([1, 2]);
  sealed.fill(8);
  show(sealed);
  const accessor = [0, 1, 2];
  let writes = "";
  Object.defineProperty(accessor, "1", {
    get() {
      return 11;
    },
    set(value: any) {
      writes += String(value);
    },
    configurable: true
  });
  accessor.fill(4);
  show([accessor, writes]);
  const partial = [0, 1, 2];
  Object.defineProperty(partial, "1", { writable: false });
  show([rejected(() => partial.fill(6)), partial]);

  const shrinking = [0, 1, 2];
  let conversions = "";
  const start: any = {
    valueOf() {
      conversions += "s";
      shrinking.length = 1;
      return 0;
    }
  };
  const end: any = {
    valueOf() {
      conversions += "e";
      return 3;
    }
  };
  shrinking.fill(5, start, end);
  show([shrinking, conversions]);
  const changing = [0, 1, 2];
  changing.fill(7, {
    valueOf() {
      Object.defineProperty(changing, "1", {
        set(value: any) {
          writes += String(value);
        }
      });
      return 0;
    }
  } as any);
  show([changing, writes]);

  const inherited = new Array(3);
  let inheritedWrites = "";
  const proto = Object.create(Array.prototype);
  Object.defineProperty(proto, "1", {
    get() {
      return 21;
    },
    set(value: any) {
      inheritedWrites += String(value);
    }
  });
  Object.setPrototypeOf(inherited, proto);
  inherited.fill(8);
  show([inherited, inheritedWrites, Object.hasOwn(inherited, "1")]);
  const during = [0, , 2];
  during.fill(6, {
    valueOf() {
      Object.setPrototypeOf(during, proto);
      return 0;
    }
  } as any);
  show([during, inheritedWrites, Object.hasOwn(during, "1")]);
  const fixedHoles = Object.seal([0, , 2]);
  show([rejected(() => fixedHoles.fill(7)), fixedHoles]);

  const global = new Array(3);
  Object.defineProperty(Array.prototype, "1", {
    set(value: any) {
      inheritedWrites += String(value);
    },
    configurable: true
  });
  global.fill(9);
  const owns = Object.hasOwn(global, "1");
  delete Array.prototype[1];
  show([global, inheritedWrites, owns]);

  const generic = { 0: "a", 1: "b", length: 2 };
  (Array.prototype as any).fill.call(generic, "x");
  show(generic);
}
