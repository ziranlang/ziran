import type { browserProbes } from "./browser.ts";

export function keyRanges({ run, group }: ReturnType<typeof browserProbes>) {
  const setup = `const k=window.IDBKeyRange;const range=k.bound(2,7,true,false);`;
  const reject = (body: string) =>
    `try{${body};print('accepted');}catch(e){print((e as Error).name);}`;
  run(
    "IDBKeyRange",
    setup +
      `print(range instanceof k,Object.prototype.toString.call(range));` +
      reject("Reflect.construct(k,[])")
  );
  group("IDBKeyRange", setup, {
    prototype: `print(Object.getPrototypeOf(range)===k.prototype,k.prototype.constructor===k);`,
    bound:
      `print(range.includes(2),range.includes(5),range.includes(7));` +
      reject("k.bound(1,1,true)") +
      reject("k.bound(5,1)"),
    includes:
      `const a=k.bound(['a',1],['a',3]);print(a.includes(['a',1]),a.includes(['a',2]),a.includes(['b',1]));` +
      reject("a.includes(NaN)"),
    only:
      `const x=new Date(1000);const a=k.only(x);x.setTime(2000);print(a.includes(new Date(1000)),a.includes(x),a.includes(1000));` +
      reject("k.only(NaN)"),
    lowerBound: `const a=k.lowerBound('ab',true);print(a.includes('ab'),a.includes('abc'),a.upper,a.upperOpen);`,
    upperBound: `const a=k.upperBound(4);print(a.includes(4),a.includes(5),a.lower,a.lowerOpen);`,
    lower: `const a=[2,3];const r=k.lowerBound(a);a[0]=9;print((r.lower as number[]).join(),r.lower===r.lower,Reflect.set(r,'lower',1));`,
    upper: `const d=new Date(1000);const r=k.upperBound(d);d.setTime(0);print((r.upper as Date).getTime(),r.upper===r.upper,Reflect.set(r,'upper',1));`,
    lowerOpen: `print(range.lowerOpen,k.lowerBound(2).lowerOpen,k.upperBound(2).lowerOpen,Reflect.set(range,'lowerOpen',false));`,
    upperOpen: `print(range.upperOpen,k.upperBound(2,true).upperOpen,k.lowerBound(2).upperOpen,Reflect.set(range,'upperOpen',true));`
  });
}
