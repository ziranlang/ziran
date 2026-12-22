/* Number methods with plain operands, operands to convert, and replacements. */
{
  console.log(Number.prototype.toFixed.call(5, "1"));
}
{
  const m = ["to", "Fixed"].join("");
  console.log((3)[m](2));
}
{
  const m = ["to", "Fixed"].join("");
  const f = (3)[m];
  console.log(f.call(3, 1));
}
{
  const { toString } = Number.prototype;
  console.log(toString.call(255, "16"));
}
{
  console.log(new Number(5) + 1, String(new Number(6)), JSON.stringify(new Number(7)));
}
{
  console.log(Object(5).toFixed(1), Object(255).toString(16));
}
{
  console.log((25)["toString"]("36"));
}
{
  console.log([1, 2].map(String).join(), [10, 11].map((n) => n.toString(2)).join());
}
{
  class N extends Number {
    half() {
      return this / 2;
    }
  }
  console.log(new N(9).half(), new N(9).toFixed("1"));
}
{
  console.log(Reflect.apply(Number.prototype.toString, 255, [16]));
}
{
  console.log(typeof (1).toFixed, (1).toFixed.name, "toFixed" in Number.prototype);
}
{
  const a = [1.25];
  console.log(a[0]?.toFixed(1), a[0].toFixed?.("1"), (void 0)?.toFixed(1));
}
{
  console.log(...[[2]].map((d) => (1.255).toFixed(...d)));
}
{
  console.log(Object.getOwnPropertyNames(Number.prototype).sort().join());
}
{
  const s = {
    toString(r) {
      return "s" + r;
    }
  };
  console.log(s.toString("2"), [1].toString(), true.toString(), 5n.toString("2"));
}
const show = (f) => {
  try {
    console.log(f());
  } catch (e) {
    console.log(e.name + ": " + (e instanceof RangeError || e instanceof TypeError));
  }
};
const x = 1234.5678;
show(() => x.toFixed(2));
show(() => x.toFixed("1"));
show(() => x.toFixed());
show(() => x.toFixed(101));
show(() => x.toFixed(null));
show(() =>
  x.toFixed({
    valueOf() {
      return 3;
    }
  })
);
show(() => NaN.toFixed(2));
show(() => x.toString(16));
show(() => (255).toString("2"));
show(() => (255).toString(1));
show(() => (255).toString(undefined));
show(() => x.toExponential());
show(() => x.toExponential("2"));
show(() => Infinity.toExponential(1000));
show(() => x.toPrecision(3));
show(() => x.toPrecision());
show(() => x.toPrecision(0));
show(() => x.toPrecision(true));
show(() => x.valueOf() + 1);
show(() => x.valueOf("argument"));
show(() => new Number(5) + 1);
show(() => `${new Number(7)}`);
show(() => Number.prototype.toFixed.call(new Number(2.345), 1));
show(() => Number.prototype.toFixed.call("x", 1));
show(
  () =>
    Number.prototype.toFixed.length +
    Number.prototype.toString.length +
    Number.prototype.valueOf.length
);
show(() => Number.prototype.toFixed.name);
show(() => Object.getOwnPropertyNames(Number.prototype).sort().join());
show(() => {
  const f = x.toFixed;
  return f.call(3, 1);
});
show(() => (3)["to" + "Fixed"](2));
show(() => (5).toLocaleString());
show(() => [1.5, 2].map((n) => n.toFixed(1)).join());
{
  const old = Number.prototype.toFixed;
  Number.prototype.toFixed = function (d) {
    return "<" + old.call(this, d) + ">";
  };
  console.log(
    (1.239).toFixed("2"),
    (1.239).toFixed(1),
    old.call(5, "1"),
    old.call(new Number(6), "3")
  );
  const text = Number.prototype.toString;
  Number.prototype.toString = function (r) {
    return "[" + text.call(this, r) + "]";
  };
  console.log(
    (10).toString("2"),
    (10).toString(2),
    (10).toString(),
    text.apply(11, ["16"]),
    `${10}`,
    `${new Number(10)}`
  );
  delete Number.prototype.toFixed;
  try {
    (1).toFixed("1");
  } catch (e) {
    console.log(e.name);
  }
}
Number.prototype.toFixed = function (d) {
  return "own" + this + d;
};
show(() => x.toFixed(2));
show(() => (3).toString(2n));
Number.prototype.twice = function () {
  return this * 2;
};
show(() => (4).twice());
