import type { Probes } from "./probes.ts";

export function syntax(p: Probes) {
  function run(
    name: string,
    body: string,
    expected: string,
    declarations = "",
    feature = name
  ) {
    p.programs.push({
      id: `syntax-${name}`,
      feature: `syntax/${feature}`,
      expected,
      source: `${declarations}\nexport function main() {\n${body}\n}`
    });
  }
  function reject(
    name: string,
    source: string,
    diagnostic: string,
    feature = name,
    parseError = false
  ) {
    p.rejections.push({
      id: `invalid-${name}`,
      feature: `syntax/${feature}`,
      source,
      diagnostic,
      parseError
    });
  }
  run(
    "ComparisonBeforeRegexpCallback",
    String.raw`let n = 0;
while (n < 1) {
  const check = (text: string) => /[\x00\r\n\x1b]/.test(text);
  print(check("clean"), check("\x00"), check("\r"), check("\n"), check("\x1b"));
  n++;
}`,
    "false true true true true",
    "",
    "RegularExpressionLiteral"
  );
  run(
    "ComparisonBeforeRegexpArray",
    String.raw`const values = [1 < 2].map(value => /[\r\n]/.test("\n")); print(values[0]);`,
    "true",
    "",
    "RegularExpressionLiteral"
  );
  run(
    "NestedTypeArgumentDelimiters",
    "print(identity<(n: number) => number>(n => n + 1)(4)); print(identity<[number, number]>([2, 3])[1]);",
    "5\n3",
    "function identity<T>(value: T): T { return value; }",
    "CallExpression"
  );
  run("ArrayLiteralExpression", "const a = [4, 2 + 3]; print(a.length, a[1]);", "2 5");
  run("ArrayType", 'const a: string[] = ["abc"]; print(a[0].length);', "3");
  run("AsExpression", 'const v: unknown = "abc"; print((v as string).length);', "3");
  p.programs.push({
    id: "await-resume",
    feature: "syntax/AwaitExpression",
    source: "export async function main() { print(1 + await Promise.resolve(6)); }",
    expected: "7"
  });
  p.programs.push({
    id: "await-contextual-literals",
    feature: "syntax/AwaitExpression",
    source: `interface Item { tag: "ok"; }
async function item(): Promise<Item> {
  return new Promise(resolve => resolve({tag: "ok"}));
}
export async function main() {
  const a: Item = await {tag: "ok"};
  const b: Item = await new Promise(resolve => resolve({tag: "ok"}));
  const pair: [number, string] = await [2, "items"];
  print(a.tag, b.tag, (await item()).tag, pair[0], pair[1]);
}`,
    expected: "ok ok ok 2 items"
  });
  reject(
    "await-explicit-promise-type",
    'async function f(): Promise<number> { return await new Promise<string>(resolve => resolve("bad")); }',
    "TS2322",
    "AwaitExpression"
  );
  reject(
    "async-resolver-argument",
    'async function f(): Promise<number> { return new Promise(resolve => resolve("bad")); }',
    "TS2345",
    "AwaitExpression"
  );
  reject(
    "await-uncontextualized-property",
    'async function f(): Promise<{tag: "ok"}> { const x = await {tag: "ok"}; return x; }',
    "TS2322",
    "AwaitExpression"
  );
  run(
    "boolean-guard-context",
    'let fn: (s: string) => string; let enabled = true; fn = enabled && (s => s); print(fn("first")); enabled = false; fn = enabled || (s => s); print(fn("second"));',
    "first\nsecond",
    "",
    "BinaryExpression"
  );
  reject(
    "boolean-guard-branch",
    "function f(change: boolean) { let on = true; if (change) on = false; const value: true = on; }",
    "TS2322",
    "BinaryExpression"
  );
  reject(
    "boolean-guard-loop",
    "function f(change: boolean) { let on = true; while (change) { on = false; change = false; } const value: true = on; }",
    "TS2322",
    "BinaryExpression"
  );
  run("BindingElement", "const { n: value = 8 } = {n: undefined}; print(value);", "8");
  run("Block", "let n = 1; { let n = 2; print(n); } print(n);", "2\n1");
  run(
    "CallSignature",
    "const f: Twice = n => n * 2; print(f(6));",
    "12",
    "interface Twice { (n: number): number }"
  );
  const recursiveCallable = `interface Parent { (): Parent; label: string; prototype: Parent }
interface Child extends Parent { prototype: Child; extra: number }`;
  p.contracts.push({
    id: "recursive-callable-interface",
    feature: "syntax/CallSignature",
    valid: `${recursiveCallable}
function probe(value: Child) { const parent: Parent = value; return parent.prototype.label; }
export function main() {}`,
    invalid: `${recursiveCallable}
function probe(value: Child) { const label: number = value.prototype.label; return label; }
export function main() {}`
  });
  reject(
    "override-declare",
    "class A { x = 1; } class B extends A { override declare x: number; }",
    "TS1040",
    "PropertyDeclaration"
  );
  reject(
    "mapped-extra",
    "type Fields = { [K in 'x']: number; y: string };",
    "TS7061",
    "MappedType"
  );
  reject(
    "mapped-any",
    "declare const data: { [K in any]: { value: string } }; data.x.missing;",
    "TS2339",
    "MappedType"
  );
  reject(
    "const-enum-call",
    "const enum E { X = Math.random() }",
    "TS2474",
    "EnumDeclaration"
  );
  reject(
    "typed-accessor-pair",
    "const obj = { get x(this: object) { return 1; }, set x(this: object, n: number) {} };",
    "TS2784",
    "GetAccessor"
  );
  reject(
    "private-extends",
    "class A { private constructor() {} } class B extends A {}",
    "TS2675",
    "ClassDeclaration"
  );
  reject(
    "shorthand-definite",
    "const a = 1; const obj = { a! };",
    "TS1255",
    "ShorthandPropertyAssignment"
  );
  reject(
    "private-chain",
    "class A { #x = 1; f() { return this?.#x; } }",
    "TS18030",
    "PropertyAccessExpression",
    true
  );
  reject(
    "private-type-key",
    "class A { #x = 1; } type X = A[#x];",
    "TS1005",
    "IndexedAccessType",
    true
  );
  reject(
    "computed-type-key",
    "type T = { ['a' + 'b'](): void };",
    "TS1170",
    "ComputedPropertyName"
  );
  reject(
    "computed-interface-key",
    "interface T { ['a' + 'b'](): void }",
    "TS1169",
    "ComputedPropertyName"
  );
  reject(
    "field-order",
    "class A { n: number; x! = 2; }",
    "TS2564",
    "PropertyDeclaration"
  );
  reject(
    "enum-await",
    "async function f(x: Promise<number>) { enum E { A = await x } }",
    "TS1308",
    "AwaitExpression"
  );
  reject(
    "postfix-field-type",
    "class Box { data?: string?; }",
    "TS17019",
    "PropertyDeclaration"
  );
  reject(
    "earlier-uninitialized-field",
    "class Box { missing: number; } let n!: number = 1;",
    "TS2564",
    "PropertyDeclaration"
  );
  run(
    "computed-accessor-pair",
    "const obj = new Box(); obj[key] = 6; print(obj[key]);",
    "6",
    "const key = 'item'; class Box { value = 0; get [key]() { return this.value; } set [key](v) { this.value = v; } }",
    "GetAccessor"
  );
  run(
    "protected-super-call",
    "new Child().read();",
    "7",
    "class Parent { protected missing?(): void; protected show() { print(7); } } class Child extends Parent { read() { super.missing && super.missing(); super.show(); } }",
    "MethodDeclaration"
  );
  reject(
    "empty-type-arguments",
    "declare function f<T>(): T; const a=f<>;",
    "TS1099",
    "ExpressionWithTypeArguments"
  );
  reject(
    "generic-dot",
    "declare function f<T>():T; const a=f<number>.name;",
    "TS1477",
    "ExpressionWithTypeArguments",
    true
  );
  reject(
    "non-generic-value",
    "function f() {} const a=f<number>;",
    "TS2635",
    "ExpressionWithTypeArguments"
  );
  reject(
    "specialized-call",
    'function id<T>(x:T):T{return x;} const f=id<number>; f("x");',
    "TS2345",
    "ExpressionWithTypeArguments"
  );
  reject(
    "decorator-chain",
    "declare const d:any; @d().decorate class A {}",
    "TS1497",
    "Decorator"
  );
  reject(
    "missing-decorator",
    "declare const d:any; @d?.x class A {}",
    "TS1497",
    "Decorator"
  );
  reject(
    "empty-call",
    "declare function f<T>():T; const a=f<>();",
    "TS1099",
    "CallExpression"
  );
  run(
    "instantiation-expression",
    "const numberId = identity<number>; print(numberId(8));",
    "8",
    "function identity<T>(value: T): T { return value; }",
    "ExpressionWithTypeArguments"
  );
  reject(
    "empty-query-arguments",
    "declare function f<T>(): T; type A = typeof f<>;",
    "TS1099",
    "TypeQuery"
  );
  reject("bigint-literal-sign", "const n: -1n = 1n;", "TS2322", "LiteralType");
  reject(
    "bigint-literal-precision",
    "const n: 9007199254740993n = 9007199254740992n;",
    "TS2322",
    "BigIntLiteral"
  );
  run(
    "bigint-literal-types",
    "const a: -16n = -0x10n; const b: 0b11n = 3n; const c: 0n = -0n; print(a + BigInt(b), c);",
    "-13 0",
    "",
    "BigIntLiteral"
  );
  reject(
    "mixed-export-alias",
    "export type A = {}; type A = {};",
    "TS2395",
    "TypeAliasDeclaration"
  );
  reject(
    "duplicate-local-alias",
    "type A = {}; type A = {};",
    "TS2300",
    "TypeAliasDeclaration"
  );
  reject(
    "protected-constructor-value",
    "class A { constructor() {} } class B { protected constructor() {} } let ctor = A; ctor = B;",
    "TS2322",
    "Constructor"
  );
  reject(
    "private-constructor-value",
    "class A { protected constructor() {} } class B { private constructor() {} } let ctor = A; ctor = B;",
    "TS2322",
    "Constructor"
  );
  run(
    "conditional-infer-constraint",
    "const a: Filter<3> = 3; const b: Filter<'x'> = 'no'; print(a, b);",
    "3 no",
    "type Filter<T> = T extends infer U extends number ? U : 'no';",
    "InferType"
  );
  reject(
    "local-before-export-alias",
    "type A = {}; export type A = {};",
    "TS2300",
    "TypeAliasDeclaration"
  );
  run(
    "implicit-constructor-value",
    "let ctor = A; ctor = B; print(ctor === B);",
    "true",
    "class A {} class B { protected constructor() {} }",
    "ClassDeclaration"
  );
  run(
    "nested-infer-conditional",
    "const answer: Test<1> = 0; print(answer);",
    "0",
    "type Test<T> = T extends (infer U extends number ? 1 : 0) ? 1 : 0;",
    "InferType"
  );
  run(
    "nested-private-base",
    "print(Base.create() instanceof Base);",
    "true",
    "class Base { private constructor() {} static create() { class Child extends Base {} return new Child(); } }",
    "ClassDeclaration"
  );
  reject(
    "const-before-label",
    "export const missing: string; label: export const next: string;",
    "TS1155",
    "VariableDeclaration"
  );
  reject(
    "prefixed-index",
    "declare const key: `item${number}`; const v = [1][key];",
    "TS7015",
    "TemplateLiteralType"
  );
  reject(
    "readonly-satisfies-mutable",
    "const a = [1, 2] as const; a satisfies number[];",
    "TS4104",
    "AsExpression"
  );
  run(
    "numeric-template-index",
    "print(at([3, 4], '0'), at([3, 4], 1));",
    "3 4",
    "function at(a: number[], i: number | `${number}`) { const v: number[][`${number}`] = a[i]; return v; }",
    "TemplateLiteralType"
  );
  run(
    "mutable-const-context",
    "const a = [1, 2] as const satisfies unknown[]; const first: 1 = a[0]; a[0] = first; print(first);",
    "1",
    "",
    "AsExpression"
  );
  reject(
    "early-static-accessor",
    "class C { static { this.x = 1; } static accessor x: number; }",
    "TS2729",
    "PropertyDeclaration"
  );
  reject(
    "before-constructor-inference",
    "class C { x; y = this.x; constructor() { this.x = 2; } }",
    "TS2729",
    "PropertyDeclaration"
  );
  reject(
    "early-static-setter",
    "class C { static { this.x = 4; } static set x(v: number) {} }",
    "TS2729",
    "SetAccessor"
  );
  reject(
    "early-instance-accessor",
    "class C { y = this.x; accessor x = 2; }",
    "TS2729",
    "PropertyDeclaration"
  );
  run(
    "early-instance-getter",
    "print(new C().y);",
    "4",
    "class C { y = this.x; get x() { return 4; } }",
    "GetAccessor"
  );
  run(
    "optional-method-omitted",
    "const obj = new Box(); print(obj.read?.() ?? 3);",
    "3",
    "class Box { read?(): number; }",
    "MethodDeclaration"
  );
  run(
    "definite-auto-accessor",
    "const obj = new Box(); obj.n = 4; print(obj.n);",
    "4",
    "class Box { accessor n!: number; }",
    "PropertyDeclaration"
  );
  reject(
    "receiver-predicate-field",
    "class C { ok: this is C; }",
    "TS2564",
    "TypePredicate"
  );
  reject(
    "receiver-predicate-definite",
    "class C { ok!: this is C; }",
    "TS1228",
    "TypePredicate"
  );
  reject(
    "receiver-predicate-property",
    "interface C { ok: this is (C); }",
    "TS1228",
    "TypePredicate"
  );
  reject(
    "receiver-predicate-getter",
    "class C { get ok(): this is C { return true; } }",
    "TS1228",
    "TypePredicate"
  );
  run(
    "receiver-predicate-method",
    "const c = new C(); print(c.ok());",
    "true",
    "class C { ok(): this is C { return true; } }",
    "TypePredicate"
  );
  reject(
    "named-variable-predicate",
    "var y: z is number;",
    "TS1005",
    "TypePredicate",
    true
  );
  reject(
    "nonshared-primitive-method",
    "declare const x: number | boolean; x.toFixed;",
    "TS2339",
    "PropertyAccessExpression"
  );
  run(
    "shared-primitive-method",
    "print(label(true));",
    "true",
    "function label(value: boolean | number) { const method: () => string = value.toLocaleString; return typeof method === 'function'; }",
    "PropertyAccessExpression"
  );
  reject(
    "no-infer-literal",
    "declare function choose<T extends string>(a: T, b: NoInfer<T>): T; choose('one', 'two');",
    "TS2345",
    "TypeReference"
  );
  reject(
    "no-infer-arity",
    "type Bad = NoInfer<string, boolean>;",
    "TS2314",
    "TypeReference"
  );
  run(
    "no-infer-value",
    "const x: 'one' = choose('one', 'one'); print(x);",
    "one",
    "function choose<T extends string>(a: T, b: NoInfer<T>): T { return b; }",
    "TypeReference"
  );
  reject(
    "iterator-inference-cycle",
    "class C { [Symbol.iterator]() { return v; } } for (var v of new C()) {}",
    "TS7023",
    "ForOfStatement"
  );
  reject(
    "next-inference-cycle",
    "class C { next() { return v; } [Symbol.iterator]() { return this; } } for (var v of new C()) {}",
    "TS7023",
    "ForOfStatement"
  );
  reject(
    "iterator-value-inference-cycle",
    "class C { next() { return { done: true, value: v }; } [Symbol.iterator]() { return this; } } for (var v of new C()) {}",
    "TS7023",
    "ForOfStatement"
  );
  run(
    "iterator-shadowed-loop-variable",
    "for (var v of new C()) { print(v); break; }",
    "3",
    "class C { next() { const v = 3; return {done:false, value:v}; } [Symbol.iterator]() { return this; } }",
    "ForOfStatement"
  );
  reject(
    "excess-for-of-bindings",
    "for (const a, b of [1]) {}",
    "TS1188",
    "ForOfStatement"
  );
  reject(
    "excess-for-in-bindings",
    "for (const a, b in {x: 1}) {}",
    "TS1091",
    "ForInStatement"
  );
  reject(
    "missing-explicit-receiver",
    "declare const x: ThisParameterType<() => number>; const n: number = x;",
    "TS2322",
    "TypeReference"
  );
  reject(
    "wrong-explicit-receiver",
    "const x: ThisParameterType<(this: string) => number> = 3;",
    "TS2322",
    "TypeReference"
  );
  run(
    "explicit-this-parameter-type",
    "const receiver: ThisParameterType<typeof read> = { n: 4 }; print(read.call(receiver));",
    "4",
    "function read(this: { n: number }) { return this.n; }",
    "TypeReference"
  );
  reject(
    "static-private-instance-read",
    "class C { #n = 3; static get #value() { return this.#n; } }",
    "TS2339",
    "GetAccessor"
  );
  reject(
    "instance-private-static-read",
    "class C { static #n = 3; get #value() { return this.#n; } }",
    "TS2339",
    "GetAccessor"
  );
  run(
    "static-private-accessor",
    "print(C.update(8));",
    "9",
    "class C { static #n = 1; static get #value(): number { return this.#n; } static set #value(v: number) { this.#n = v; } static update(v: number) { C.#value = v + C.#value; return C.#value; } }",
    "GetAccessor"
  );
  reject(
    "private-brand-unknown",
    "class C { #n = 3; has(x: any) { return #n in (x as unknown); } }",
    "TS2571",
    "BinaryExpression"
  );
  reject(
    "private-brand-number",
    "class C { #n = 3; has() { return #n in 1; } }",
    "TS2322",
    "BinaryExpression"
  );
  reject(
    "private-brand-null",
    "class C { #n = 3; has() { return #n in null; } }",
    "TS18050",
    "BinaryExpression"
  );
  reject(
    "private-brand-parentheses",
    "class C { #n = 3; has(x: object) { return (#n) in x; } }",
    "TS1451",
    "BinaryExpression"
  );
  run(
    "private-brand",
    "print(C.has(new C()), C.has({}));",
    "true false",
    "class C { #n = 3; static has(x: object) { return #n in x; } }",
    "BinaryExpression"
  );
  run(
    "assertion-precedence",
    "print(inspect(4), C.has(new C()));",
    "x4 true",
    "function inspect(n: number) { return 'x' + n satisfies string; } class C { #n = 1; static has(v: object) { return #n in v as unknown; } }",
    "SatisfiesExpression"
  );
  reject(
    "satisfies-relational-result",
    "function f(v: object) { return 'x' in v satisfies object; }",
    "TS1360",
    "SatisfiesExpression"
  );
  reject(
    "default-function-namespace",
    "export default function f() {} namespace f { export const x = 1; }",
    "TS2652",
    "ModuleDeclaration"
  );
  reject("coalesce-bool", "const x = false ?? true;", "TS2869", "BinaryExpression");
  reject(
    "coalesce-comparison",
    "function f(n: number) { return n < 4 ?? false; }",
    "TS2869",
    "BinaryExpression"
  );
  reject("coalesce-null", "const x = null ?? 3;", "TS2871", "BinaryExpression");
  reject(
    "loop-union-back-edge",
    "declare function len(s: string): number; function f(cond: boolean) { let x: string | number = ''; while (cond) { x = len(x); } }",
    "TS2345",
    "WhileStatement"
  );
  reject(
    "loop-async-back-edge",
    "declare function len(s: string): Promise<number>; async function f(cond: boolean) { let x: string | number; x = ''; while (cond) { x = await len(x); } }",
    "TS2345",
    "WhileStatement"
  );
  run(
    "loop-union-guard",
    "let x: string | number = 'abc'; while (typeof x === 'string') { x = x.length; } print(x);",
    "3",
    "",
    "WhileStatement"
  );
  reject(
    "async-qualified-promise",
    "namespace X { export class P<T> extends Promise<T> {} } async function f(): X.P<void> {}",
    "TS1064",
    "ClassDeclaration"
  );
  reject(
    "spread-array-arity",
    "declare function take(a: number): void; take(...[1, 2]);",
    "TS2554",
    "SpreadElement"
  );
  reject(
    "spread-array-element",
    "declare function take(a: number, b: string): void; take(...[1, 2]);",
    "TS2345",
    "SpreadElement"
  );
  reject(
    "spread-array-variable",
    "declare function take(a: number, b: number): void; const pair = [1, 2]; take(...pair);",
    "TS2556",
    "SpreadElement"
  );
  run(
    "spread-array-positions",
    "print(join(...[1, 'a'], ...[2, 'b']));",
    "1a2b",
    "function join(a: number, b: string, c: number, d: string) { return a + b + c + d; }",
    "SpreadElement"
  );
  run(
    "switch-null-labels",
    "print(describe('hi'));",
    "value",
    "function describe(x: string) { switch (x) { case null: case undefined: return 'missing'; default: return 'value'; } }",
    "CaseClause"
  );
  reject(
    "switch-incompatible-label",
    "function f(x: string) { switch(x) { case 2: break; } }",
    "TS2678",
    "CaseClause"
  );
  reject(
    "coalesce-chain",
    "function f(x: number | null) { return x ?? 3 ?? 5; }",
    "TS2869",
    "BinaryExpression"
  );
  run(
    "constrained-membership",
    "print(has('x', { x: 1 }), has('y', { x: 1 }));",
    "true false",
    "function has<K extends string>(k: K, obj: object) { return k in obj; }",
    "BinaryExpression"
  );
  reject(
    "boolean-membership",
    "function has<K extends boolean>(k: K, obj: object) { return k in obj; }",
    "TS2322",
    "BinaryExpression"
  );
  run(
    "infer-argument-bound",
    "const n: Test<42> = 42; const s: Test<'x'> = 'no'; print(n, s);",
    "42 no",
    "type Num<T extends number> = T; type Test<T> = T extends Num<infer U> ? U : 'no';",
    "InferType"
  );
  reject(
    "infer-bound-conflict",
    "type Num<T extends number> = T; type Test<T> = T extends Num<infer U extends string> ? U : never;",
    "TS2344",
    "InferType"
  );
  run(
    "static-unique-symbol",
    "print(typeof X.key, X.key === X.key);",
    "symbol true",
    "class X { static readonly key: unique symbol = Symbol('x'); }",
    "PropertyDeclaration"
  );
  run(
    "registered-unique-symbol",
    "const key: unique symbol = Symbol.for('x'); print(key === Symbol.for('x'));",
    "true",
    "",
    "VariableDeclaration"
  );
  reject(
    "copied-unique-symbol",
    "declare const key: unique symbol; class X { static readonly value: unique symbol = key; }",
    "TS2322",
    "PropertyDeclaration"
  );
  reject(
    "iterator-without-iterable",
    "declare const g: Iterator<number>; const values = [...g];",
    "TS2488",
    "SpreadElement"
  );
  reject(
    "generator-callback-return",
    "declare function use(g: () => IterableIterator<number, void>): void; use(function* () {try {return 2;} finally {yield 1;}});",
    "TS2345",
    "YieldExpression"
  );
  reject(
    "generator-callback-yield",
    'declare function use(g: () => IterableIterator<number, void>): void; use(function* () {yield "wrong";});',
    "TS2345",
    "YieldExpression"
  );
  run(
    "generator-callback-void",
    "print([...use(function* () {yield 2; return;})].join(','));",
    "2",
    "function use(g: () => IterableIterator<number, void>) {return g();}",
    "YieldExpression"
  );
  reject(
    "generator-loop-input",
    "declare const g: Generator<number, void, string>; for(const n of g) {}",
    "TS2763",
    "ForOfStatement"
  );
  reject(
    "generator-pattern-input",
    "declare const g: Generator<number, void, string>; const [n] = g;",
    "TS2765",
    "ArrayBindingPattern"
  );
  reject(
    "generator-argument-input",
    "declare const g: IterableIterator<number, void, string>; declare function use(...args: number[]):void; use(...g);",
    "TS2764",
    "SpreadElement"
  );
  reject(
    "generator-spread-input",
    "declare const g: Generator<number, void, string>; const values = [...g];",
    "TS2764",
    "SpreadElement"
  );
  run(
    "generator-spread-optional",
    "print([...numbers()].join(','));",
    "1,2",
    "function* numbers(): Generator<number, void, string | undefined> { yield 1; yield 2; }",
    "SpreadElement"
  );
  run(
    "mapped-loop-key",
    "print(count({a:1,b:2}));",
    "2",
    "function count<T>(o: {[P in keyof T]: T[P]}) {let n=0; let k: keyof T; for(k in o) {n++;} return n;}",
    "ForInStatement"
  );
  reject(
    "unrelated-loop-key",
    "function f<T,U>(o: {[P in keyof U]: U[P]}) {let k: keyof T; for(k in o) {}}",
    "TS2405",
    "ForInStatement"
  );
  run(
    "template-union-spans",
    "print(make('a', 'y'));",
    "a_y",
    "type A = 'a' | 'b'; type B = 'x' | 'y'; function make(a: A, b: B) { const key: `${A}_${B}` = `${a}_${b}` as const; return key; }",
    "TemplateExpression"
  );
  reject(
    "template-union-order",
    "type A = 'a' | 'b'; type B = 'x' | 'y'; function make(a: A, b: B) { const key: `${A}_${B}` = `${b}_${a}`; }",
    "TS2322",
    "TemplateExpression"
  );
  reject(
    "nullable-regexp-index",
    "const result = /a/.exec('abc'); const match = result[0];",
    "TS18047",
    "ElementAccessExpression"
  );
  reject(
    "optional-array-index",
    "function first(values?: number[]) {return values[0];}",
    "TS18048",
    "ElementAccessExpression"
  );
  run(
    "guarded-array-index",
    "print(first([4]), first());",
    "4 0",
    "function first(values?: number[]) {return values?.[0] ?? 0;}",
    "ElementAccessExpression"
  );
  run(
    "mapped-loop-read",
    "print(sum({x:4,y:5}));",
    "9",
    "function sum<T>(o:{[P in keyof T]:number}) {let n=0; for(const k in o) {n+=o[k];} return n;}",
    "ForInStatement"
  );
  reject(
    "unrelated-mapped-read",
    "function get<T,U>(o:{[P in keyof T]:T[P]}, k:keyof U) {return o[k];}",
    "TS2536",
    "ElementAccessExpression"
  );
  reject(
    "qualified-symbol-value",
    "declare namespace N { const s: unique symbol; } declare const o: { [N.s]: number }; const bad: string = o[N['s']];",
    "TS2322",
    "ElementAccessExpression"
  );
  reject(
    "distinct-symbol-owners",
    "declare namespace N { const s: unique symbol; } declare namespace M { const s: unique symbol; } declare const o: { [N.s]: number }; o[M['s']];",
    "TS7053",
    "ElementAccessExpression"
  );
  reject(
    "const-method-write",
    "const o = {set(){this.x=2;}, x:1} as const;",
    "TS2540",
    "AsExpression"
  );
  reject(
    "nested-const-write",
    "const o = {x:{y:1}} as const; o.x.y=2;",
    "TS2540",
    "AsExpression"
  );
  run(
    "mutable-method-write",
    "const o = {x:1, set(){this.x=2;}}; o.set(); print(o.x);",
    "2",
    "",
    "MethodDeclaration"
  );
  run(
    "mixed-pattern-index",
    "const names: Names = { hello: 'world', 'data-id': 'item' }; print(names.hello);",
    "world",
    "interface Names { [key: string]: string; readonly [key: `data-${string}`]: 'item'; }",
    "IndexSignature"
  );
  run(
    "disjoint-pattern-index",
    "const data: Data = {other:2}; print(data.other);",
    "2",
    "interface Data { [k: `x-${string}`]: string; [k: `y-${string}`]: string; other: number; }",
    "IndexSignature"
  );
  reject(
    "duplicate-pattern-index",
    "interface Data { [k: `x-${string}`]: string; [l: `x-${string}`]: number; }",
    "TS2374",
    "IndexSignature"
  );
  reject(
    "incompatible-pattern-index",
    "interface Data { [k: `x-${string}`]: number; [l: string]: string; }",
    "TS2413",
    "IndexSignature"
  );
  reject(
    "pattern-index-property",
    "interface Data { [k: `x-${string}`]: number; 'x-a': string; }",
    "TS2411",
    "IndexSignature"
  );
  run(
    "pattern-index-lookup",
    "const x: Data = {apple:42,blue:'sky'}; const n: number=x.apple; const s: string=x.blue; print(n,s);",
    "42 sky",
    "interface Data { [k:`a${string}`]:number; [k:`b${string}`]:string; }",
    "IndexSignature"
  );
  reject(
    "pattern-index-wrong-type",
    "interface Data { [k:`a${string}`]:number; [k:`b${string}`]:string; } const x:Data={apple:'red'};",
    "TS2322",
    "IndexSignature"
  );
  // A destructured catch binding shadows outer variables. Redeclaring it
  // with var inside the catch is an early JS error (see flow_types.py).
  run(
    "catch-object-shadow",
    "var x = 1; try { throw { x: 2 }; } catch ({ x }: any) { x = 3; print(x); } print(x);",
    "3\n1",
    "",
    "CatchClause"
  );
  run(
    "catch-array-shadow",
    "var x = 1; try { throw [4]; } catch ([x]: any) { print(x); } print(x);",
    "4\n1",
    "",
    "CatchClause"
  );
  reject(
    "catch-unknown-shadow",
    "try {} catch ({ x }) { var x; }",
    "TS2339",
    "CatchClause"
  );
  reject(
    "implicit-this-default",
    "function f(x = this) { return x; }",
    "TS2683",
    "FunctionDeclaration"
  );
  reject(
    "later-parameter-default",
    "function f(x = y, y = 1) { return x; }",
    "TS2373",
    "FunctionDeclaration"
  );
  run(
    "optional-undefined-overlap",
    "const f = { a: undefined } as Foo; print(f.a === undefined);",
    "true",
    "interface Foo { a?: string; b: string; }",
    "AsExpression"
  );
  run(
    "optional-union-overlap",
    "print(test({ b: 'ok' }, { a: undefined }));",
    "false",
    "function test(f: { a?: string; b: string }, g: { a: number | undefined }) { return f === g; }",
    "BinaryExpression"
  );
  reject(
    "optional-null-overlap",
    "interface Foo { a?: string; b: string; } const f = { a: null } as Foo;",
    "TS2352",
    "AsExpression"
  );
  reject(
    "required-undefined-overlap",
    "interface Foo { a: string; b: string; } const f = { a: undefined } as Foo;",
    "TS2352",
    "AsExpression"
  );
  reject("variable-predicate", "var x: this is string;", "TS1228", "TypePredicate");
  reject(
    "unbound-this-query",
    "function f() { let n: typeof this.x = 1; }",
    "TS2683",
    "TypeQuery"
  );
  reject(
    "field-this-key",
    "class C { [this.key] = 1; }",
    "TS1166",
    "ComputedPropertyName"
  );
  reject(
    "interface-numeric-index",
    "interface Row { x: number } function f(r: Row) { const a: { [i: number]: any } = r; }",
    "TS2322",
    "IndexSignature"
  );
  reject(
    "dynamic-override",
    "let key = 'x'; class A {} class B extends A { override [key]() {} }",
    "TS4127",
    "ComputedPropertyName"
  );
  const receiverGuard = `class Base { isChild(): this is Child { return this instanceof Child; } }
class Child extends Base { value = 1; }`;
  p.contracts.push({
    id: "receiver-guard",
    feature: "syntax/TypePredicate",
    valid: `${receiverGuard} function read(x: Base) { if (x.isChild()) return x.value; return 0; } export function main() {}`,
    invalid: `${receiverGuard} function read(x: Base) { if (x.isChild()) { const bad: string = x.value; return bad; } return 0; } export function main() {}`
  });
  reject(
    "getter-this",
    "const obj = { get x(this: object) { return 1; } };",
    "TS2784",
    "GetAccessor"
  );
  reject(
    "setter-this",
    "const obj = { set x(this: object, n: number) {} };",
    "TS2784",
    "SetAccessor"
  );
  reject(
    "interface-override",
    "interface Obj { override run(): void }",
    "TS1070",
    "MethodSignature"
  );
  reject(
    "constructor-visibility",
    "class C { protected constructor(n: number); constructor(n: number) {} }",
    "TS2385",
    "Constructor"
  );
  reject(
    "override-order",
    "class A { f() {} } class B extends A { async override f() {} }",
    "TS1029",
    "MethodDeclaration"
  );
  reject("optional-label", "type T = [item: string?];", "TS5086", "TupleType");
  reject("rest-label", "type T = [items: ...string[]];", "TS5087", "TupleType");
  reject(
    "RecursiveCallableReturn",
    `interface Source { (): number; self: Source }
interface Target { (): string; self: Target }
function probe(value: Source) { const target: Target = value; return target; }
export function main() {}`,
    "TS2322",
    "CallSignature"
  );
  run(
    "CaseBlock",
    'let s = ""; switch (1 as number) { case 1: s += "a"; case 2: s += "b"; } print(s);',
    "ab"
  );
  run(
    "CaseClause",
    'switch ("b" as string) { case "a": print(1); break; case "b": print(2); }',
    "2"
  );
  run(
    "CatchClause",
    'try { throw { code: 5 }; } catch (e) { if (e && typeof e === "object" && "code" in e) print(e.code); }',
    "5"
  );
  run("ClassExpression", "const Box = class { n = 7; }; print(new Box().n);", "7");
  run(
    "ClassStaticBlockDeclaration",
    "print(Box.n);",
    "5",
    "class Box { static n = 2; static { this.n += 3; } }"
  );
  run(
    "ComputedPropertyName",
    'const k = "n"; const v = {[k + "1"]: 8}; print(v.n1);',
    "8"
  );
  run("ConditionalExpression", "let n = 0; print(n ? ++n : 9, n);", "9 0");
  run(
    "ConditionalType",
    'const v: PickValue<true> = "yes"; print(v.length);',
    "3",
    "type PickValue<T> = T extends true ? string : number;"
  );
  run(
    "Constructor",
    "const box = new Box(8); print(box.n, box.outer, box.read());",
    "9 4 6",
    "const n = 4; const delta = 2; class Box { n: number; outer: typeof n = n; read = () => this.outer + delta; constructor(n: number) { var delta = 1; this.n = n + delta; } }"
  );
  run(
    "ConstructorReceiverDefault",
    `const a = new A();
const b = new B();
print(a.equal(), b.ref === b, new A(a).ref === a, new B(b).ref === b);`,
    "true true true true",
    `class A {
  ref: A;
  constructor(f: A = this) { this.ref = f; }
  equal() { return this.ref === this; }
}
class B {
  ref: B;
  constructor(f: B = this) { this.ref = f; }
}`,
    "Constructor"
  );
  run(
    "ConstructorType",
    "const C: new () => Box = Box; print(new C().n);",
    "3",
    "class Box { n = 3; }"
  );
  run(
    "ConstructSignature",
    "const C: Factory = Box; print(new C().n);",
    "5",
    "interface Factory { new(): Box } class Box { n = 5; }"
  );
  run("DebuggerStatement", "let n = 1; debugger; print(++n);", "2");
  reject(
    "Decorator",
    "function replace(value: Function) { return 42; } @replace class Box {} export function main() { print(new Box()); }",
    "TS1270"
  );
  run(
    "UndefinedParameter",
    "print(missing(undefined),ignore(undefined));",
    "true undefined",
    "function missing(value:undefined){return value===undefined;} function ignore(value:void){return typeof value;}",
    "VoidExpression"
  );
  reject(
    "LegacyMethodDecorator",
    "declare function legacy(target:object,key:string,descriptor:PropertyDescriptor):void; class Box { @legacy method(){} }",
    "TS1241",
    "Decorator"
  );
  run(
    "ShadowedObject",
    "const box=new Object(); print(box.value,box.who(),box instanceof Object);",
    "5 7 true",
    "export class Object { static id=7; x=5; get value(){return this.x;} who(){return Object.id;} }",
    "GetAccessor"
  );
  run(
    "SuperAssignmentPatterns",
    "Derived.assign();",
    "4\n7",
    `class Base { static set x(n:number){this.y=n;} static y=0; }
     class Derived extends Base {
       static assign(){[super.x]=[4]; print(this.y); ({x:super.x}={x:7}); print(this.y);}
     }`,
    "SetAccessor"
  );
  run(
    "RemoveReadonly",
    "const x:Writable<{readonly n:number}>={n:3}; x.n=4; const y:Writable<readonly [number,number]>=[1,2]; y[0]=5; print(x.n,y[0]);",
    "4 5",
    "type Writable<T> = { -readonly [P in keyof T]: T[P] };",
    "MappedType"
  );
  reject(
    "AddReadonly",
    "type Frozen<T> = { +readonly [P in keyof T]: T[P] }; const x:Frozen<{n:number}>={n:3}; x.n=4;",
    "TS2540",
    "MappedType"
  );
  run(
    "DefaultClause",
    "switch (8 as number) { case 3: print(3); break; default: print(9); }",
    "9"
  );
  run(
    "DeleteExpression",
    'const x: {a?: number} = {a: 2}; print(delete x.a, "a" in x);',
    "true false"
  );
  run(
    "ElementAccessExpression",
    "const a = [3, 8]; const i = 1; a[i]++; print(a[i]);",
    "9"
  );
  run("EmptyStatement", "let n = 0; for (; n < 3; n++); print(n);", "3");
  run(
    "EnumMember",
    "print(Flags.Both);",
    "3",
    "enum Flags { A = 1, B = 2, Both = A | B }"
  );
  // Import each binding from the module under test. Merely printing the
  // original local variable would still work if the export were ignored.
  for (const [kind, dependency, bindings, expression, expected] of [
    ["ExportAssignment", "const n = 3; export default n * 3;", "answer", "answer", "9"],
    ["ExportDeclaration", 'export {n} from "./helper.ts";', "{n}", "n", "8"],
    [
      "ExportSpecifier",
      "const value = 4; export {value as answer};",
      "{answer}",
      "answer",
      "4"
    ],
    ["NamedExports", "const a = 2, b = 3; export {a, b};", "{a, b}", "a + b", "5"],
    [
      "NamespaceExport",
      'export * as point from "./helper.ts";',
      "{point}",
      "point.n",
      "8"
    ]
  ]) {
    const id = `syntax-${kind}`;
    p.programs.push({
      id,
      feature: `syntax/${kind}`,
      dependency,
      expected,
      source: `import ${bindings} from "./${id}-module.ts";\nexport function main() { print(${expression}); }`
    });
  }
  run("ExpressionStatement", "let n = 2; n *= 3; print(n);", "6");
  run(
    "ExpressionWithTypeArguments",
    "print(new Item().value);",
    "4",
    "class Box<T> { constructor(public value: T) {} } class Item extends Box<number> { constructor() { super(4); } }"
  );
  reject(
    "ExternalModuleReference",
    'import helper = require("./helper.ts"); export function main() { print(helper.n); }',
    "TS1202"
  );
  run(
    "FunctionExpression",
    "const f = function square(n: number) { return n * n; }; print(f(4));",
    "16"
  );
  run("FunctionType", "const f: (x: number) => number = n => n + 1; print(f(8));", "9");
  run(
    "GetAccessor",
    "print(new Box().twice);",
    "12",
    "class Box { n = 6; get twice() { return this.n * 2; } }"
  );
  run(
    "HeritageClause",
    "print(new Child().value());",
    "5",
    "class Base { value() { return 4; } } class Child extends Base { value() { return super.value() + 1; } }"
  );
  run(
    "TryStatementFinallyTransfers",
    `print(replaced(), rethrown());
let seen = "";
outer: for (let i = 0; i < 3; i++) {
  for (;;) {
    try { seen += i; if (i === 1) throw Error("lost"); break; }
    finally { seen += "f"; if (i < 2) continue outer; break outer; }
  }
}
print(seen);`,
    "2 caught inner\n0f1f2f",
    `function replaced(): number { try { return 1; } finally { return 2; } }
function rethrown(): string {
  try { try { throw Error("inner"); } finally { replaced(); } }
  catch (error) { return "caught " + (error as Error).message; }
}`,
    "TryStatement"
  );
  run(
    "TryStatementStackOverflow",
    `for (const start of [0, 1]) {
  try { print(deep(start)); }
  catch (error) { print(error instanceof RangeError, (error as Error).name); }
}
print("alive");`,
    "true RangeError\ntrue RangeError\nalive",
    "function deep(n: number): number { return 1 + deep(n + 1); }",
    "TryStatement"
  );
  const effects =
    "function flag(): boolean { return true; } function text(): string | null { return 'abc'; }";
  run(
    "DoStatementAssigns",
    `let done: boolean, value: string | null = null;
do { done = flag(); value = text(); } while (!done || value === null);
let n: number, i = 0;
do { n = i; if (i++ < 2) continue; } while (i < 3);
let last: number;
outer: do { last = 1; for (;;) { if (flag()) break outer; continue outer; } } while (true);
print(done, value.length, n, last);`,
    "true 3 2 1",
    effects,
    "DoStatement"
  );
  for (const [name, body] of [
    ["Skipped", "do { if (flag()) n = 1; } while (flag()); print(n);"],
    ["Continue", "do { if (flag()) continue; n = 1; } while (n > 2);"],
    ["Break", "do { if (flag()) break; n = 1; } while (flag()); print(n);"],
    [
      "Label",
      "outer: do { for (;;) { if (flag()) break outer; else break; } n = 1; } while (flag()); print(n);"
    ]
  ]) {
    reject(
      `DoStatement${name}`,
      `${effects} export function main() { let n: number; ${body} }`,
      "TS2454",
      "DoStatement"
    );
  }
  for (const [name, declarations, body, expected] of [
    [
      "Recursive",
      `function settle(value: unknown): unknown {
  return typeof value === "function" ? settle((value as () => unknown)()) : value;
}`,
      "print(settle(() => () => 3));",
      "3"
    ],
    [
      "Cast",
      `function keep(value: unknown): unknown {
  return typeof value === "function" ? (value as () => unknown) : value;
}`,
      "print(typeof keep(() => 3));",
      "function"
    ],
    [
      "Arguments",
      `function call(value: unknown): unknown {
  return typeof value === "function"
    ? (value as (first: number, ...rest: string[]) => unknown)(1)
    : value;
}`,
      "print(call((first: number) => first));",
      "1"
    ],
    [
      "Constructor",
      `class Item { size = 4; }
function size(value: unknown): unknown {
  return typeof value === "function" ? new (value as new () => Item)().size : value;
}`,
      "print(size(Item));",
      "4"
    ],
    [
      "RecursiveType",
      `type Again = () => Again | number;
function settle(value: Again | number): number {
  return typeof value === "function" ? settle(value()) : value;
}`,
      "print(settle(() => () => 3));",
      "3"
    ]
  ]) {
    run(`TypeOfFunction${name}`, body, expected, declarations, "TypeOfExpression");
  }
  reject(
    "TypeOfFunctionSignature",
    `export function main() {
  const value: unknown = main;
  if (typeof value === "function") { const call: () => unknown = value; print(call); }
}`,
    "TS2322",
    "TypeOfExpression"
  );
  const reference =
    "function ref<T>(value: T): { current: T } { return { current: value }; }";
  run(
    "ObjectLiteralWidensConstants",
    `const box = ref({ a: SIZE, b: ALIAS, c: { d: SIZE }, e: true ? SIZE : 2 });
box.current.a = 5; box.current.b = 6; box.current.c.d = 7; box.current.e = 8;
print(box.current.a, box.current.b, box.current.c.d, box.current.e);`,
    "5 6 7 8",
    `const SIZE = 1000; const ALIAS = SIZE; ${reference}`,
    "ObjectLiteralExpression"
  );
  for (const [name, constant] of [
    ["Annotation", "const SIZE: 1 = 1;"],
    ["Assertion", "const SIZE = 1 as const;"]
  ]) {
    reject(
      `ObjectLiteralConstant${name}`,
      `${constant} ${reference} export function main() { ref({ size: SIZE }).current.size = 5; }`,
      "TS2322",
      "ObjectLiteralExpression"
    );
  }
  run("IfStatement", "let n = 2; if (n > 3) n = 0; else n++; print(n);", "3");
  run(
    "ImportAttribute",
    "print(data.n);",
    "7",
    'import data from "./data.json" with {type: "json"};'
  );
  run(
    "ImportAttributes",
    "print(data.n + 2);",
    "9",
    'import data from "./data.json" with {"type": "json",};'
  );
  run(
    "ImportSpecifierJson",
    "print(twice, n + 1, m === n);",
    "14 8 true",
    'const twice = n * 2; import {n, n as m} from "./data.json"; export {n as again} from "./data.json";',
    "ImportSpecifier"
  );
  reject(
    "ImportSpecifierJson",
    'import {absent} from "./data.json"; export function main() { print(absent); }',
    "TS2305",
    "ImportSpecifier"
  );
  run(
    "ImportClause",
    "print(value + n);",
    "19",
    'import value, {n} from "./helper.ts";'
  );
  run("ImportDeclaration", "print(n);", "8", 'import {n} from "./helper.ts";');
  run(
    "ImportEqualsDeclaration",
    "print(A.n);",
    "6",
    "namespace Outer { export namespace Inner { export const n = 6; } } import A = Outer.Inner;"
  );
  run(
    "ImportSpecifier",
    "print(local);",
    "8",
    'import {n as local} from "./helper.ts";'
  );
  run("ImportType", 'const x: import("./helper.ts").Point = {x: 9}; print(x.x);', "9");
  run(
    "IndexSignature",
    `const x: {[k: string]: number} = {a: 2, 1: 7};
     const n: number = first(x);
     print(x["a"], n + 1);`,
    "2 8",
    "function first<T>(x: {[k: number]: T}): T { return x[1]; }"
  );
  run(
    "InferType",
    "const x: Item<number[]> = 8; print(x + 1);",
    "9",
    "type Item<T> = T extends (infer E)[] ? E : never;"
  );
  run(
    "IntersectionType",
    `const x: {a: number} & {b: number} = {a: 2, b: 3};
     const f = ((v: string | number) => v) as unknown as Both;
     const n: number = f(x.a + x.b);
     const s: string = f("blue");
     print(n + 1, s);`,
    "6 blue",
    "type Both = ((x: number) => number) & ((x: string) => string);"
  );
  run(
    "LabeledStatement",
    "let n = 0; outer: for (let i = 0; i < 3; i++) { for (let j = 0; j < 3; j++) { n++; if (j === 1) break outer; } } print(n);",
    "2"
  );
  run("LiteralType", 'const sign: "up" = "up"; print(sign);', "up");
  run(
    "MappedType",
    'const x: { [K in "a" | "b"]: number } = {a: 2, b: 5}; print(x.b);',
    "5"
  );
  run(
    "MetaProperty",
    "print(new Base().direct, new Child().direct);",
    "true false",
    "class Base { direct: boolean; constructor() { this.direct = new.target === Base; } } class Child extends Base {}"
  );
  // A dangling decorator creates a MissingDeclaration during parser recovery.
  reject("MissingDeclaration", "export function main() {}\n@unfinished", "TS1146");
  run(
    "ModuleBlock",
    "print(Shape.area());",
    "6",
    "namespace Shape { const side = 3; export function area() { return side * 2; } }"
  );
  run(
    "ModuleDeclaration",
    "print(Units.cm);",
    "100",
    "namespace Units { export const cm = 100; }"
  );
  run("NamedImports", "print(n + m);", "13", 'import {n, m} from "./helper.ts";');
  run(
    "NamedTupleMember",
    'const item: [label: string, count: number] = ["p", 4]; print(item[0], item[1]);',
    "p 4"
  );
  reject(
    "NamespaceExportDeclaration",
    "export as namespace Coverage; export function main() {}",
    "TS1315"
  );
  run(
    "NamespaceImport",
    "print(point.n + point.m);",
    "13",
    'import * as point from "./helper.ts";'
  );
  run(
    "NewExpression",
    "const a = new Box(); const b = new Box(); a.n++; print(a.n, b.n);",
    "2 1",
    "class Box { n = 1; }"
  );
  run(
    "NonNullExpression",
    'const a: (string | undefined)[] = ["hello"]; print(a[0]!.length);',
    "5"
  );
  run("NoSubstitutionTemplateLiteral", "print(`one\\ntwo`);", "one\ntwo");
  run("NumericLiteral", "print(0x2a, 0b101, 1_024, 1.25e2);", "42 5 1024 125");
  run(
    "ObjectLiteralExpression",
    'const obj = {n: 3, label: "a"}; print(obj.label, obj.n);',
    "a 3"
  );
  run("OmittedExpression", "const a = [1, , 3]; print(a.length, 1 in a);", "3 false");
  run(
    "OptionalType",
    "const a: [number, string?] = [7]; print(a.length, a[1]);",
    "1 undefined"
  );
  run("ParenthesizedExpression", "print((2 + 3) * 4);", "20");
  run(
    "ParenthesizedType",
    'const a: (number | string)[] = [2, "hi"]; print(a[1]);',
    "hi"
  );
  run("PostfixUnaryExpression", "let n = 7; print(n++, n);", "7 8");
  run("PrefixUnaryExpression", "let n = 7; print(--n, n);", "6 6");
  run("PropertyAssignment", "const a = {count: 4 + 3}; print(a.count);", "7");
  run(
    "PropertyDeclaration",
    "print(new Box().n);",
    "4",
    "class Box { readonly n: number = 4; }"
  );
  run(
    "QualifiedName",
    "const x: Unit.Length = 6; print(x);",
    "6",
    "namespace Unit { export type Length = number; }"
  );
  run(
    "RestType",
    'const x: [string, ...number[]] = ["sum", 3, 4]; print(x.length, x[2]);',
    "3 4"
  );
  run(
    "ReturnStatement",
    "print(f(0), f(3));",
    "7 3",
    "function f(n: number) { if (n === 0) return 7; return n; }"
  );
  run("SemicolonClassElement", "print(new Box().n);", "2", "class Box { ; n = 2; ; }");
  run(
    "SetAccessor",
    "const box = new Box(); box.twice = 14; print(box.n);",
    "7",
    "class Box { n = 0; set twice(x: number) { this.n = x / 2; } }"
  );
  run(
    "ShorthandPropertyAssignment",
    "const n = 4; const box = {n}; print(box.n);",
    "4"
  );
  run("SourceFile", "print(total);", "6", "const base = 3; const total = base * 2;");
  run("StringLiteral", 'print("\\u0041\\x42", "花");', "AB 花");
  // The checker expands a tuple spread into a SyntheticExpression per argument
  // in getEffectiveCallArguments. The second must match the number parameter.
  reject(
    "SyntheticExpression",
    'function take(s: string, n: number) {} export function main() { const pair: [string, boolean] = ["x", true]; take(...pair); }',
    "TS2345"
  );
  run(
    "TaggedTemplateExpression",
    "print(tag`n=${4}!`);",
    "n=8!",
    "function tag(parts: TemplateStringsArray, n: number) { return parts[0] + (2 * n) + parts[1]; }"
  );
  run("TemplateLiteralType", 'const x: `id-${number}` = "id-42"; print(x);', "id-42");
  run(
    "TemplateLiteralTypeSpan",
    'type Key = `${"x" | "y"}:${number}`; const key: Key = "x:5"; print(key);',
    "x:5"
  );
  run("TemplateSpan", "const x = 3; print(`a${x}b${x + 1}c`);", "a3b4c");
  run(
    "ThisType",
    "print(new Child().self().n);",
    "8",
    "class Base { self(): this { return this; } } class Child extends Base { n = 8; }"
  );
  run("ThrowStatement", "try { throw 6; } catch (e) { print(e); }", "6");
  run("TupleType", 'const x: [number, string] = [4, "a"]; print(x[0], x[1]);', "4 a");
  run(
    "TypeAssertionExpression",
    'const x: unknown = "hello"; print((<string>x).length);',
    "5"
  );
  run("TypeLiteral", "const x: {n: number} = {n: 8}; print(x.n);", "8");
  run(
    "TypeOfExpression",
    'print(typeof 3, typeof "x", typeof undefined);',
    "number string undefined"
  );
  run(
    "TypeOperator",
    'const key: keyof Point = "x"; print(key);',
    "x",
    "interface Point { x: number; y: number }"
  );
  run("TypeQuery", "const a = {n: 2}; const b: typeof a = {n: 5}; print(b.n);", "5");
  run("VariableDeclaration", "let x: number = 4; x += 2; print(x);", "6");
  run(
    "VariableDeclarationList",
    "let a = 2, b = a + 1, c = a * b; print(a, b, c);",
    "2 3 6"
  );
  run(
    "VariableStatement",
    "const base = 4; let amount = base; amount++; print(base, amount);",
    "4 5"
  );
  run("VoidExpression", "let n = 0; print(void ++n, n);", "undefined 1");
  reject(
    "WithStatement",
    "export function main() { with ({n: 4}) { print(3); } }",
    "TS1101"
  );
  run(
    "YieldExpression",
    "const g = values(); print(g.next().value, g.next().value);",
    "3 4",
    "function* values() { yield 3; yield 4; }"
  );
  run(
    "MethodDeclaration",
    "print(new Box().add(4));",
    "9",
    "class Box { n = 5; add(x: number) { return this.n + x; } }"
  );
  run(
    "MethodSignature",
    "const v: Scale = { twice(n) { return n * 2; } }; print(v.twice(3));",
    "6",
    "interface Scale { twice(n: number): number }"
  );

  // Observe TSX evaluation order through side effects, without depending on a
  // particular representation of an element or needing a display server.
  for (const [kind, expression, expected] of [
    ["JsxAttribute", '<div id={mark("a")} />', "a"],
    ["JsxAttributes", '<div id={mark("a")} className={mark("b")} />', "ab"],
    ["JsxClosingElement", '<div><span>{mark("a")}</span>{mark("b")}</div>', "ab"],
    ["JsxClosingFragment", '<div><>{mark("a")}</>{mark("b")}</div>', "ab"],
    ["JsxElement", '<div id={mark("a")}>{mark("b")}</div>', "ab"],
    ["JsxExpression", '<div>{mark("x" + "y")}</div>', "xy"],
    ["JsxFragment", '<>{mark("a")}{mark("b")}</>', "ab"],
    ["JsxNamespacedName", '<svg:path id={mark("s")} />', "s"],
    ["JsxOpeningElement", '<div id={mark("a")}><span id={mark("b")} /></div>', "ab"],
    ["JsxOpeningFragment", '<><span id={mark("s")} /></>', "s"],
    ["JsxSelfClosingElement", '<span id={mark("s")} />', "s"],
    ["JsxSpreadAttribute", '<div {...{id: mark("x")}} className={mark("y")} />', "xy"]
  ]) {
    p.programs.push({
      id: `syntax-${kind}`,
      feature: `syntax/${kind}`,
      tsx: true,
      expected,
      source: `let trace = "";\nfunction mark(s: string) { trace += s; return s; }\nexport function main() { const element = ${expression}; print(trace); }`
    });
  }

  // As in TypeScript, a tag with a dynamic type is a component whose props
  // cannot be checked — wrapper components print as any in module views.
  // The component runs when the element builds, so the value must be
  // callable; a null tag is a runtime error, not a type error.
  p.programs.push({
    id: "syntax-jsx-dynamic-component",
    feature: "syntax/JsxElement",
    tsx: true,
    expected: "ok",
    source: `const Row: any = () => "";\nexport function main() { const element = <Row />; print("ok"); }`
  });
  p.rejections.push({
    id: "syntax-jsx-tag-not-callable",
    feature: "syntax/JsxElement",
    tsx: true,
    source: `const Bad: { id: number } = { id: 1 };\nexport function main() { const element = <Bad />; print(element); }`,
    diagnostic: "TS2604"
  });
}
