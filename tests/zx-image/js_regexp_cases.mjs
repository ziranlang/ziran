// One corpus runs against Node and against the image-linked C99 adapter.
export function cases(R, print) {
  let count = 0;
  function check(name, fn) {
    let value;
    try {
      value = fn();
    } catch (error) {
      value = { error: error.name };
    }
    print(name + ":" + JSON.stringify(value));
    count++;
  }
  function result(re, text) {
    const m = re.exec(text);
    return {
      match: m === null ? null : Array.from(m),
      index: m === null ? undefined : m.index,
      groups: m === null ? undefined : m.groups,
      indices: m === null ? undefined : m.indices,
      indexGroups: m === null || !m.indices ? undefined : m.indices.groups,
      lastIndex: re.lastIndex
    };
  }
  for (const flags of [
    "",
    "u",
    "v",
    "y",
    "g",
    "d",
    "s",
    "i",
    "m",
    "dgimsuy",
    "dgimsvy"
  ]) {
    check("flags " + flags, () => {
      const re = new R("(?<letter>a)(b)?", flags);
      return [re.flags, re.source, result(re, "aB"), result(re, "aB")];
    });
  }
  for (const flags of ["gg", "uv", "vu", "z", "G", "yy", "dd", " "]) {
    check("bad flags " + flags, () => new R("", flags));
  }
  for (const flags of ["", "u", "v", "g", "gu", "gv", "y", "uy", "vy"]) {
    check("unicode " + flags, () => {
      const re = new R(".", flags);
      re.lastIndex = 1;
      return result(re, "😀x");
    });
    check("lone surrogate " + flags, () => result(new R(".", flags), "\ud800"));
  }
  for (const flags of ["", "g", "y", "gy"]) {
    for (const last of [-3, -0, 0, 0.9, 1, 2, 3, 4, NaN, Infinity, "1", undefined]) {
      check("lastIndex " + flags + " " + String(last), () => {
        const re = new R("a", flags);
        re.lastIndex = last;
        return [result(re, "ba"), result(re, "ba")];
      });
    }
    check("lastIndex conversion " + flags, () => {
      const log = [];
      const re = new R("a", flags);
      re.lastIndex = {
        valueOf() {
          log.push("number");
          return 1;
        }
      };
      const match = re.exec("ba");
      return [log, match && match.index, typeof re.lastIndex];
    });
    check("lastIndex readonly " + flags, () => {
      const re = new R("a", flags);
      Object.defineProperty(re, "lastIndex", { writable: false });
      return result(re, "a");
    });
    check("zero width exec " + flags, () => {
      const re = new R("(?:)", flags);
      return [result(re, "x"), result(re, "x")];
    });
  }
  for (const pair of [
    ["^a.$", "im", "x\nAb\ny"],
    ["a.b", "s", "a\nb"],
    ["(?<head>a)(?<tail>b)?", "d", "a"],
    ["(?<=(a))b", "d", "ab"],
    ["(?<!a)b", "g", "cb"],
    ["(?<x>a)\\k<x>", "u", "aa"],
    ["(a|(b))+", "d", "ba"],
    ["[\\p{ASCII}&&\\p{Letter}]", "v", "1A"],
    ["[\\q{ab|cd}]", "v", "xcd"],
    ["[[a-z]--[aeiou]]+", "v", "abc"],
    ["\\p{Script=Greek}+", "u", "xαβ"],
    ["k", "iu", "K"],
    ["s", "iu", "ſ"],
    ["(a)?\\1b", "", "b"]
  ]) {
    check("pattern " + pair.join("/"), () => result(new R(pair[0], pair[1]), pair[2]));
  }
  for (const replacement of [
    "$$",
    "$&",
    "$`",
    "$'",
    "$1/$2/$3",
    "$01/$10/$99",
    "$<left>/$<missing>",
    "$$&:$&"
  ]) {
    check("replacement " + replacement, () =>
      "zabaz".replace(new R("(?<left>a)(b)?", "g"), replacement)
    );
  }
  check("replacement callback", () => {
    const log = [];
    const re = new R("(?<x>a)(b)?", "g");
    const text = "ab-a".replace(re, (...args) => {
      log.push([args, re.lastIndex]);
      return "X";
    });
    return [text, log, re.lastIndex];
  });
  check("replaceAll", () => "a-a".replaceAll(new R("a", "g"), "[$&]"));
  check("replaceAll nonglobal", () => "a".replaceAll(new R("a"), "x"));
  for (const limit of [undefined, 0, 1, 2, 3, -1, 2.9, 4294967296, NaN]) {
    for (const text of ["", "a,b,,c", "😀x"]) {
      check("split " + text + " " + String(limit), () =>
        text.split(new R("(,)|(?:)", "u"), limit)
      );
    }
  }
  for (const flags of ["g", "gu", "gv", "gy", "dgu"]) {
    check("matchAll " + flags, () => {
      const re = new R("(?<x>.)?", flags);
      re.lastIndex = 1;
      const iterator = "😀a".matchAll(re);
      re.lastIndex = 0;
      return [
        Array.from(iterator, (m) => [Array.from(m), m.index, m.groups, m.indices]),
        re.lastIndex
      ];
    });
  }
  check("matchAll nonglobal", () => Array.from("a".matchAll(new R("a"))));
  check("match empty unicode", () => "😀a".match(new R("(?:)", "gu")));
  check("search restores index", () => {
    const re = new R("a", "g");
    re.lastIndex = -0;
    return ["ba".search(re), Object.is(re.lastIndex, -0)];
  });
  check("custom exec gets each time", () => {
    const log = [];
    const re = new R("a", "g");
    let next = 0;
    Object.defineProperty(re, "exec", {
      get() {
        log.push("get");
        return function (text) {
          log.push([this === re, text]);
          return next++ ? null : { 0: "a", length: 1, index: 0 };
        };
      }
    });
    return ["a".match(re), log];
  });
  check("custom exec primitive", () => {
    const re = new R("a");
    re.exec = () => 1;
    return re.test("a");
  });
  check("species split", () => {
    const log = [];
    const re = new R(",");
    re.constructor = {
      [Symbol.species]: function (pattern, flags) {
        log.push([pattern === re, flags]);
        return new R(pattern, flags);
      }
    };
    return ["a,b".split(re), log];
  });
  check("species matchAll", () => {
    const log = [];
    const re = new R("a", "g");
    re.constructor = {
      get [Symbol.species]() {
        log.push("species");
        return R;
      }
    };
    return [Array.from("a".matchAll(re), (m) => m.index), log];
  });
  check("constructor identity", () => {
    const re = new R("a", "g");
    return [R(re) === re, new R(re) === re, new R(re, "i").flags];
  });
  check("source and toString", () => [new R("").source, new R("a/b\n").toString()]);
  check("borrowed flags", () =>
    Object.getOwnPropertyDescriptor(R.prototype, "flags").get.call({
      global: true,
      unicodeSets: true
    })
  );
  check("prototype source", () => R.prototype.source);
  check("incompatible receiver", () => R.prototype.exec.call({}, "a"));
  print("cases:" + count);
}
