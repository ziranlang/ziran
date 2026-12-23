// The same lines are refused as by TypeScript.
interface P { id: string }
function decl() { throw new Error("x"); }
const falls = (n: number) => { if (n) throw 1; };
const typed = (): void => { throw 1; };
const later = async () => { throw 1; };
class K { m() { throw 1; } }
const e1: number = decl();
const e2: number = falls(1);
const e3: number = typed();
const e4: number = later();
const e5: number = new K().m();
const bad = () => { throw 1; };
function open(p: P | undefined) { if (!p) bad(); return p.id; }
function maybe(p: P | undefined) { if (p) return p; }
const e6: P = maybe(undefined);
function loose(p: P | undefined) { if (p) { console.log(1); } return p; }
const e7: P = loose(undefined);
