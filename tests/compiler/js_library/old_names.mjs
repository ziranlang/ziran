console.log(
  escape("aé漢 +/@*_-.😀~!"),
  unescape("%u6F22%E9%zz%u12%%41%u"),
  unescape(escape("ünï漢\0")),
  escape(),
  escape(null),
  escape({
    toString() {
      return "x y";
    }
  }),
  escape.length,
  unescape.name,
  typeof globalThis.escape
);
console.log(
  [" a ".trimLeft(), " a ".trimRight(), "\u00a0b\ufeff".trimRight().length],
  typeof "".trimLeft,
  decodeURIComponent(escape("\xc3\xa9")),
  escape(encodeURIComponent("é"))
);
const o = {
  trimRight() {
    return 7;
  }
};
console.log(o.trimRight());
const { trimLeft } = String.prototype;
console.log(trimLeft.call("  q"));
