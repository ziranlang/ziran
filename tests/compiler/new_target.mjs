// new.target, alone and beside `this`, in every kind of function.
function F(a) { if (!new.target) return new F(a); this.a = a; }
console.log(new F(1).a, F(2).a, new F(3) instanceof F);
function G() { this.k = new.target === undefined ? "call" : new.target.name; const f = () => [this.k, new.target === G]; return f; }
const obj = {}; console.log(G.call(obj)().join(), obj.k, new G()().join());
class S extends F { constructor(a) { super(a); this.b = 2; } }
const s = new S(7); console.log(s.a, s.b, s instanceof S, s instanceof F, s.constructor.name);
class Other {} const r = Reflect.construct(F, [1], Other); console.log(r.a, r instanceof Other, r instanceof F);
function H() { if (!(this instanceof H)) return new H(); this.ok = true; } console.log(H().ok, new H().ok);
function P(...rest) { if (!new.target) return new P(...arguments); this.n = rest.length + arguments.length; } console.log(P(1, 2).n, P.length, P.name, F.length);
function K() { if (new.target === K) throw new TypeError("abstract"); this.made = new.target.name; }
class L extends K {} console.log(new L().made); try { new K(); } catch (e) { console.log(e.message); }
const B = F.bind(null, 5); console.log(new B().a, B().a);
const o = { m() { return [this === o, new.target]; } }; console.log(o.m().join());
class Kinds { static async m() { return new.target; } n() { return new.target; } get g() { return new.target; } static s = new.target; f = () => new.target; }
console.log(await Kinds.m(), new Kinds().n(), new Kinds().g, Kinds.s, new Kinds().f());
const plain = { m() { return new.target; }, async a() { return new.target; } };
console.log(plain.m(), await plain.a());
async function af() { return new.target; } console.log(await af());
function* gf() { yield new.target; } console.log(gf().next().value);
const e = async function () { return new.target; }; console.log(await e());
class Hidden { #m() { return new.target; } t() { return this.#m(); } } console.log(new Hidden().t());
