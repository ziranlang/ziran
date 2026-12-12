// Each program uses the same body in an isolated JavaScript realm and on all three Ziran targets.
export const interactions = {
  "signed-zero-and-nan": `print([Object.is(-0, 0), Object.is(NaN, NaN), 1 / -0].join(','));`,
  "safe-integer-limit": `const n = 9007199254740991; print([n + 1 === n + 2, Number.isSafeInteger(n + 1)].join(','));`,
  "bigint-mixed-add": `try { print(1n + 1); } catch (error) { print(error instanceof TypeError); }`,
  "bigint-zero-divisor": `try { print(17n / 0n); } catch (error) { print(error instanceof RangeError); }`,
  "surrogate-and-iterator": `const s = 'a😀b'; print([s.length, [...s].length, s.codePointAt(1)].join(','));`,
  "sparse-array-callback": `let calls = 0; const a = [1,,3].map(x => { calls++; return x * 2; }); print([calls, 1 in a, a.join(':')].join(','));`,
  "missing-key-short-circuit": `let hits = 0; const read = obj => obj?.[hits++] ?? 'missing'; print([read(null), read(['ok']), hits].join(','));`,
  "closure-and-finally": `let n = 0; function read() { try { return () => n; } finally { n += 1; } } const get = read(); print(get());`,
  "destructure-default": `let n = 0; const [a = ++n, b = ++n, c = ++n] = [0, undefined, null]; print([a,b,c,n].join(','));`,
  "class-super-closure": `class A { value() { return 7; } } class B extends A { get() { return () => super.value() + 1; } } print(new B().get()());`,
  "iterator-finally": `let closed = false; function* values() { try { yield 1; yield 2; } finally { closed = true; } } for (const v of values()) { if (v) break; } print(closed);`,
  "map-equality-and-overwrite": `const m = new Map(); m.set(-0, 1); m.set(+0, 2); m.set(NaN, 3); print([m.size, m.get(-0), m.get(NaN)].join(','));`,
  "invalid-uri-escape": `try { print(decodeURIComponent('%C0%80')); } catch (error) { print(error instanceof URIError); }`,
  "empty-reduce": `try { print([].reduce((a,b) => a+b)); } catch (error) { print(error instanceof TypeError); }`,
  "json-trailing-comma": `try { print(JSON.parse('[1,]')); } catch (error) { print(error instanceof SyntaxError); }`,
  "regexp-zero-length": `print('abc'.replace(/(?=b)/g, '-'));`
};

export const invalid = {
  "tuple-bound": `const xs: [number, string] = [1, 'x']; const result = xs[2];`,
  "readonly-write": `const item: {readonly id: number} = {id: 1}; item.id = 2;`,
  "generic-bound": `function size<T extends {length:number}>(x:T){ return x.length; } size(42);`,
  "bad-discriminant": `type State = {kind: 'ok', value: string} | {kind:'error', code:number}; const x: State = {kind:'ok', code:2};`,
  "missing-argument": `function sum(a:number, b:number) { return a + b; } sum(1);`,
  "missing-expression": `const x = ;`,
  "never-assignment": `const impossible: never = 1;`,
  "optional-access": `function nameLength(x?: string) { return x.length; }`
};

// A separate PRNG stream per case keeps earlier cases stable as the run grows.
export function generate(seed: number, index: number) {
  let state = (seed + Math.imul(index + 1, 0x9e3779b9)) >>> 0;
  function next() {
    state = (Math.imul(state, 1664525) + 1013904223) >>> 0;
    return state / 0x100000000;
  }
  const pick = <T>(options: T[]) => options[Math.floor(next() * options.length)];
  const integer = () => Math.floor(next() * 257) - 128;
  const value = () =>
    pick([integer(), integer(), 0, 1, -1, 31, 32, 2147483647, -2147483648, 4294967295]);
  function expression(depth: number): string {
    if (!depth || next() < 0.25) {
      return `(${value()})`;
    }
    return `(${expression(depth - 1)} ${pick(["+", "-", "*", "^", "|", "&", "<<", ">>", ">>>"])} ${expression(depth - 1)})`;
  }
  const xs = JSON.stringify([value(), integer(), value(), integer()]);
  const a = value(),
    b = integer();
  const s = JSON.stringify(
    pick(["a😀b", "", "abc", "é\u0301", "a,b,,c", " x\ty "]).repeat(
      1 + Math.floor(next() * 3)
    )
  );
  const cases = [
    ["operators", `print(${expression(3)});`],
    [
      "map-filter",
      `const a = ${xs}; print(a.map(n => n + (${b})).filter(n => n % ${pick([2, 3, 5])} !== 0).join(','));`
    ],
    [
      "unicode-slice",
      `const s = ${s}; const part = s.slice(${integer() % 8}, ${integer() % 8}); print([part.length, part.charCodeAt(0), part.codePointAt(0)].join(','));`
    ],
    [
      "closure",
      `function add(x = 0){return (y = 0) => x + y;} const f = add(${a}); print(${xs}.reduce((sum,n) => sum + f(n), ${b}));`
    ],
    [
      "array-splice",
      `const a = ${xs}; const r = a.splice(${integer() % 7}, ${integer() % 5}, ${b}); print(r.join(',') + ':' + a.join(','));`
    ],
    [
      "bigint",
      `print(String((BigInt(${a}) * BigInt(${b})) % BigInt(${pick([3, 13, 101])})));`
    ],
    [
      "signed-shift",
      `print([(${a}) << (${b}), (${a}) >> (${b}), (${a}) >>> (${b})].join(','));`
    ],
    [
      "nullish",
      `const a = [null, undefined, 0, false, '', ${a}]; print(a.map(x => x ?? ${b}).join(','));`
    ]
  ];
  const [kind, source] = cases[index % cases.length];
  return { id: `${kind}-${index}`, source };
}
