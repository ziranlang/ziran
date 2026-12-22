// Independent programs: one unsupported construct cannot hide other results.
export const cases = [
  [
    "mapped-generic-return",
    "syntax/TypeReference",
    "function fieldView<T extends {tag:string}>(source:T){const a:Readonly<T>=source;const b:Partial<T>=a;const c:Readonly<Partial<T>>=b;return c;} export function main(){const original={tag:'ok',value:3};const v=fieldView(original);original.value++;print(v.tag,v.value);}",
    "ok 4"
  ],
  [
    "annotated-any-assignment",
    "syntax/VariableDeclaration",
    "export function main(){let item:any;item=3;const text:string=item;item='ok';if(typeof item==='string'){item=4;const next:boolean=item;print(text,next);}}",
    "3 4"
  ],
  [
    "union-index-read-write",
    "syntax/UnionType",
    "function updateEntry(obj:{[n:number]:number}|{[n:number]:string},i:number){const old:string|number=obj[i];obj[i]='end';print(old,obj[i]);} export function main(){updateEntry({1:5},1);updateEntry({2:'abc'},2);}",
    "5 end\nabc end"
  ],
  [
    "enum-number-absorption",
    "syntax/EnumDeclaration",
    "enum Phase{Start,Next} enum StartOnly{Zero} function getPhase(n:Phase|number){const value:StartOnly=n;return value;} export function main(){print(getPhase(Phase.Start),getPhase(7));}",
    "0 7"
  ],
  [
    "generic-spread-members",
    "syntax/ObjectLiteralExpression",
    "function cloneFields<T>(v:T){return {...v};} function copyFields<T extends {id:number}>(v:T){return {...v};} export function main(){const obj={id:1,label:'old'};const a=cloneFields(obj);const b=copyFields(obj);a.label='a';b.label='b';print(obj.label,a.label,b.label);}",
    "old a b"
  ],
  [
    "paired-accessor-context",
    "syntax/GetAccessor",
    "export function main(){const a={get read(){return x=>x.length;},set read(fn:(x:string)=>number){}};const b={set read(fn:(x:string)=>number){},get read(){return x=>x.length+1;}};print(a.read('abcd'),b.read('xy'));}",
    "4 3"
  ],
  [
    "break-assignment-paths",
    "syntax/WhileStatement",
    "function route(flag:boolean){let label:string;while(true){if(flag){label='left';break;}label='right';break;}let suffix:string;for(;;){suffix='!';break;}return label+suffix;} export function main(){print(route(true),route(false));}",
    "left! right!"
  ],
  [
    "readonly-rest-copy",
    "syntax/ObjectBindingPattern",
    "type DataRecord={name:string;inner:{value:number}};export function main(){const src:Readonly<DataRecord>={name:'orig',inner:{value:2}};const {inner,...copy}=src;copy.name='copy';inner.value++;const next={...src};next.name='next';print(src.name,copy.name,next.name,next.inner.value);}",
    "orig copy next 3"
  ],
  [
    "generic-method-input",
    "syntax/MethodSignature",
    "type ReceiverSlot<T>={put(cb:T):void};function useSlot(slot:ReceiverSlot<(v:unknown)=>void>){const specific:ReceiverSlot<(v:string)=>void>=slot;specific.put(s=>print(s.toUpperCase()));} export function main(){useSlot({put(cb:(v:unknown)=>void){cb('ok');}});}",
    "OK"
  ],
  [
    "readonly-locale-list",
    "syntax/TypeReference",
    "export function main(){const locales:Readonly<string[]>=['de-DE','en-US'];const en=new Intl.Locale('en-US');print((1234).toLocaleString(en),(1234).toLocaleString(locales),new Intl.NumberFormat([en]).format(1234));const de=new Intl.Locale('de-DE');const tr=new Intl.Locale('tr');print((1234n).toLocaleString([de]),'i'.toLocaleUpperCase(tr),'I'.toLocaleLowerCase([tr]));const d=new Date(0);print(d.toLocaleDateString(en,{timeZone:'UTC'}),d.toLocaleString([de,en],{timeZone:'UTC'}));}",
    "1,234 1.234 1,234\n1.234 İ ı\n1/1/1970 1.1.1970, 00:00:00"
  ],
  [
    "enum-literal-values",
    "syntax/EnumDeclaration",
    "enum SwitchState{Off,On} enum LetterCode{A='x'} export function main(){const state:SwitchState=1;const first:0=SwitchState.Off;const letter:'x'=LetterCode.A;print(state,first,letter);}",
    "1 0 x"
  ],
  [
    "tuple-numeric-properties",
    "syntax/ArrayLiteralExpression",
    "interface Slots {0:string;2:number;} function view(s:Slots){return s[0]+':'+s[2];} export function main(){const values:Slots=['run',true,4];const pair:[string,boolean,number]=['end',false,9];print(view(values),view(pair),view(['next',0,5]));}",
    "run:4 end:9 next:5"
  ],
  [
    "method-parameter-variance",
    "syntax/ClassDeclaration",
    "interface Wide{run(x:string):string;} class Narrow {run(x:string):string;run(x:'ok'){return x.toUpperCase();}} export function main(){const instance:Wide=new Narrow();print(instance.run('ok'));}",
    "OK"
  ],
  [
    "loop-initializer-assignment",
    "syntax/ForStatement",
    "export function main(){let label:string;for(label='ready';label.length<3;label+='!'){}print(label);for(var i=1;i<4;i++){}print(i);}",
    "ready\n4"
  ],
  [
    "catch-narrowing-intl-overloads",
    "syntax/CatchClause",
    "function explain(x:unknown){try{throw x;}catch(e){if(e instanceof Error)return e.message;if(e && typeof e==='object' && 'code' in e && typeof e.code==='string')return e.code.toUpperCase();return 'other';}} function pick(x:number):string;function pick(x:bigint):string;function pick(x:number|bigint){return typeof x;} export function main(){print(explain(new Error('oops')),explain({code:'ok'}),explain(42));const nf=new Intl.NumberFormat('en-US');print(nf.formatToParts()[0].type,nf.formatToParts(undefined)[0].value,nf.format(23n),nf.format('1.25'));print(pick(2n),pick(2));}",
    "oops OK other\nnan NaN 23 1.25\nbigint number"
  ],
  [
    "tuple-parameter-defaults",
    "syntax/FunctionDeclaration",
    "function pair([a,b='idle']=[3]){return b+':'+a;} function sum([a=1,b=2]=[]){return a+b;} export function main(){print(pair(),pair([7]),pair([9,'done']));print(sum(),sum([]),sum([4]),sum([4,5]));}",
    "idle:3 idle:7 done:9\n3 3 6 9"
  ],
  [
    "getter-return-flow",
    "syntax/ClassDeclaration",
    "class Reader {constructor(readonly n:number){} get value(){if(this.n>0)return this.n;throw new RangeError('empty');} get failure():never{throw new Error('read');} } export function main(){const r=new Reader(6);const obj={get label(){let s='';for(let i=0;i<3;i++)s+='a';return s;}};print(r.value,obj.label);try{print(r.failure);}catch{print('caught');}}",
    "6 aaa\ncaught"
  ],
  [
    "namespace-binding-exports",
    "syntax/ModuleDeclaration",
    "namespace Pack {   export const [first,,...tail] = [1,2,3,4];   export const {a: alias, nested:{value}, b=7} = {a:'x', nested:{value:9}, b:5};   export function total(){return first+value+b;} } export function main(){print(Pack.first,Pack.alias,Pack.value,Pack.tail.join(','),Pack.total());}",
    "1 x 9 3,4 15"
  ],
  [
    "binding-index-zero",
    "syntax/ObjectBindingPattern",
    "export function main(){const {0:first,1:second}=[4,'text'];const a:number=first,b:string=second;const [n,[s,{x,y}]=['default',{x:1,y:false}]]=[2,['value',{x:3,y:true}]];print(a,b,n,s,x,y);}",
    "4 text 2 value 3 true"
  ],
  [
    "class-computed-getter-keys",
    "syntax/ClassDeclaration",
    "let reads=0; const keys={ get id(){reads++;return reads===1?'first':'second';} }; class Example { get [keys.id](){return 7;} set [keys.id](value:number){reads+=value;} } export function main(){const item:any=new Example();item.second=3;print(reads,item.first);}",
    "5 7"
  ],
  [
    "class-protected-origin",
    "syntax/ClassDeclaration",
    "class Base { protected value=3; read(){return this.value;} } interface Tagged extends Base { label:string; } class Item extends Base implements Tagged { value=7; label='ok'; } class Box<T> { static id<T>(x:T):T {return x;} } export function main(){const x:Tagged=new Item();print(x.label,x.read(),Box.id('done'),/^[\\u{61}-\\u{7A}]+$/u.test('abc'));}",
    "ok 7 done true"
  ],
  [
    "class-field-override",
    "syntax/ClassDeclaration",
    "class A {static readonly label='class'; constructor(readonly x:number) {this.x = x+1;} } class B extends A {constructor(readonly x:number) {super(x); this.x = x+3;} } class C extends A {constructor(public x:number) {super(x); this.x=x*2;} } class D extends A {static read(input: typeof D) {return input.label;} } export function main(){const a=new A(1);const b=new B(1);const c=new C(1);c.x++;const d=new D(4);print(a.x,b.x,c.x,d.x,D.read(D));}",
    "2 4 3 5 class"
  ],
  [
    "interface-private-base",
    "syntax/ClassDeclaration",
    "class Counter { #n=3; add(a: Extended){a.#n++; return a.#n;} } interface Tagged { label: string; } interface Item extends Tagged, Counter {} interface Extended extends Item {} class Labelled extends Counter {label='ok';} export function main(){const a=new Labelled();const b=new Counter();print(b.add(a),a.add(a),a.label);}",
    "4 5 ok"
  ],
  [
    "class-base-value",
    "syntax/HeritageClause",
    "let calls=0; class Base { static category='base'; constructor(public value:number){} read(){return this.value;} } function choose(){calls++;return {Base};} class Derived extends (choose()).Base { read(){return super.read()+1;} } const Alias=Base; class Offset extends Alias { constructor(n:number){super(n+3);} } export function main(){const a=new Derived(2);const b=new Derived(9);const c=new Offset(4);print(calls,a.read(),b.read(),Derived.category,c.read());}",
    "1 3 10 base 7"
  ],
  [
    "class-mixin-constructor",
    "syntax/HeritageClause",
    "type Constructor = new (...args:any[]) => {}; class Person {static group='people';constructor(public id:number){} } function Tagged<T extends Constructor>(Base:T){return class extends Base {tag='hello';read(){return this.tag;}};} const WithTag=Tagged(Person); function Marked<T extends Constructor>(Base:T){return class extends Base {static mark=5; value=4;};} const Both=Marked(WithTag); export function main(){const x=new Both(7); print(x.id,x.read(),x.value,Both.group,Both.mark);}",
    "7 hello 4 people 5"
  ],
  [
    "array-element-flow",
    "syntax/ArrayLiteralExpression",
    "export function main(){const items=[];items[0]=7;items[1]='ok';const word:string=items[1];const data=[];for(let i=0;i<3;i++)data.push(i*i);data['push'](5);const num:number=data[2];print(word,num,data.join('-'));}",
    "ok 4 0-1-4-5"
  ],
  [
    "deferred-binding",
    "syntax/ArrowFunction",
    "export function main(){const read=()=>({later});const later=7;const sum=(n:number):number=>n? n+sum(n-1):0;print(read().later,sum(4));}",
    "7 10"
  ],
  [
    "symbol-keyed-getter",
    "syntax/ComputedPropertyName",
    "export function main(){const key=Symbol.for('value');const item={get [key](){return 12;}};const value:number=item[key];print(value,'key='+String(key),`${String(key)}`);}",
    "12 key=Symbol(value) Symbol(value)"
  ],
  [
    "arithmetic",
    "syntax/BinaryExpression",
    "export function main(){print(1+2*3,7/2,2**8);}",
    "7 3.5 256"
  ],
  [
    "bitwise",
    "syntax/BinaryExpression",
    "export function main(){print(-1>>>0,5&3,1<<31);}",
    "4294967295 1 -2147483648"
  ],
  [
    "closure-capture",
    "syntax/ArrowFunction",
    "export function main(){let x=2;const f=()=>++x;print(f(),f());}",
    "3 4"
  ],
  [
    "callback-unused-arguments",
    "syntax/CallExpression",
    "function call(f:(a:number)=>number){return f(9);}export function main(){const f=()=>{let x=7;return x;};print(call(f));}",
    "7"
  ],
  [
    "closure-guarded-const",
    "syntax/FunctionDeclaration",
    "function make(x:number[]|undefined):()=>number{if(x===undefined)return ()=>0;const values=x;function count():number{return values.length;}return count;}export function main(){print(make(undefined)(),make([2,3])());}",
    "0 2"
  ],
  [
    "default-parameter",
    "syntax/Parameter",
    "function f(x=3){return x+1;}export function main(){print(f(),f(8));}",
    "4 9"
  ],
  [
    "recursion",
    "syntax/FunctionDeclaration",
    "function f(n:number):number{return n<2?1:n*f(n-1);}export function main(){print(f(6));}",
    "720"
  ],
  [
    "for-loop",
    "syntax/ForStatement",
    "export function main(){let n=0;for(let i=0;i<5;i++){n+=i;}print(n);}",
    "10"
  ],
  [
    "while-loop",
    "syntax/WhileStatement",
    "export function main(){let n=0;while(n<3)n++;print(n);}",
    "3"
  ],
  [
    "do-loop",
    "syntax/DoStatement",
    "export function main(){let n=0;do{n++;}while(n<3);print(n);}",
    "3"
  ],
  [
    "for-of",
    "syntax/ForOfStatement",
    "export function main(){let n=0;for(const x of [1,2,3])n+=x;print(n);}",
    "6"
  ],
  [
    "for-in",
    "syntax/ForInStatement",
    'export function main(){let n="";for(const k in {a:1,b:2})n+=k;print(n);}',
    "ab"
  ],
  [
    "break",
    "syntax/BreakStatement",
    "export function main(){let n=0;for(let i=0;i<9;i++){if(i===3)break;n++;}print(n);}",
    "3"
  ],
  [
    "continue",
    "syntax/ContinueStatement",
    "export function main(){let n=0;for(let i=0;i<5;i++){if(i===2)continue;n++;}print(n);}",
    "4"
  ],
  [
    "switch",
    "syntax/SwitchStatement",
    'function f(x:number){switch(x){case 2:return "yes";default:return "no";}}export function main(){print(f(2),f(3));}',
    "yes no"
  ],
  [
    "template",
    "syntax/TemplateExpression",
    "export function main(){const n=3;print(`n=${n}`);}",
    "n=3"
  ],
  [
    "destructuring-object",
    "syntax/ObjectBindingPattern",
    "export function main(){const {x,y}={x:2,y:3};print(x+y);}",
    "5"
  ],
  [
    "destructuring-array",
    "syntax/ArrayBindingPattern",
    "export function main(){const [a,b]=[2,3];print(a+b);}",
    "5"
  ],
  [
    "destructuring-iterable",
    "syntax/ArrayBindingPattern",
    `export function main(){
  const [a,,b=9,...r]=new Set([1,2,3,4]);const [[k,v]]=new Map([["k",7]]);const [c,d,e="z"]="é😀";
  let x=0,y:number[]=[];[x,...y]=new Set([5,6]);const read=([p,q=8]:Iterable<number>)=>p+q;
  print([a,b,r.join(),k,v,c,d,e,x,y[0],read(new Set([1]))].join("|"));}`,
    "1|3|4|k|7|é|😀|z|5|6|9"
  ],
  [
    "destructuring-closes",
    "syntax/ArrayBindingPattern",
    `export function main(){let n=0;function*g(){try{yield 1;yield 2;}finally{n++;}}
  const [a]=g();const one=n;const [b,c,d]=g();for(const [e] of [g()])n+=10*e;print(a,one,b+c,d,n);}`,
    "1 1 3 undefined 13"
  ],
  [
    "destructuring-generator",
    "syntax/ArrayBindingPattern",
    `export function main(){function*g(){const [a,b=yield 1]=new Set([2]);const {c,...r}={c:3,d:4};yield a+b+c+r.d;}
  const i=g();i.next();print(i.next(10 as never).value);}`,
    "19"
  ],
  [
    "array-spread",
    "syntax/SpreadElement",
    "export function main(){const a=[1,2];print([...a,3].length);}",
    "3"
  ],
  [
    "generator-spread",
    "syntax/SpreadElement",
    'function* g(){yield 4;yield 5;}export function main(){print([1,...g()].join(","),Math.max(...g()));}',
    "1,4,5 5"
  ],
  [
    "object-spread",
    "syntax/SpreadAssignment",
    "type P={id:string;py:string;ts:string};type E=Pick<P,'py'|'ts'>;function over(v:E){return {...v,py:'p'};}function need(x:E){return x.py+x.ts;}const k=need(over({py:'',ts:'t'}));export function main(){const a={x:2};print({...a,y:3}.x,k);}",
    "2 pt"
  ],
  [
    "optional-chain",
    "syntax/PropertyAccessExpression",
    'function f(x:{a:number, read?:(v:number)=>number}|undefined){let n=0;print(x?.a,x?.read?.(++n),x?.["read"]?.(++n),n);}export function main(){f(undefined);f({a:3});f({a:4,read:(v:number)=>v+2});}',
    "undefined undefined undefined 0\n3 undefined undefined 0\n4 3 4 2"
  ],
  [
    "optional-call-cast-receiver",
    "syntax/CallExpression",
    "function pick(){return {f:()=>7};} export function main(){const o={f:()=>7,none:null as null|(()=>number)};const nothing:any=undefined;print((o as any).f?.(),o!.f?.(),(o as any)?.f(),(<any>o).f?.(),(pick() as any).f?.());print((o as any).none?.(),(nothing as any)?.f(),(nothing as any)?.f.g,delete (o as any)?.none);}",
    "7 7 7 7 7\nundefined undefined undefined true"
  ],
  [
    "optional-call-wrapped-receiver",
    "syntax/SatisfiesExpression",
    "class Named{id='me';g?:(v:number)=>string;f(v?:number):string{return this.id+(v??'');}both(){return (this as any).f?.()+(this as Named)!.f?.();}} export function main(){const x=new Named();const none=null as Named|null;let calls=0;const next=()=>++calls;print((x)!.f?.(1),(x as Named)?.f?.(2),(<any>x).f?.(3),(x satisfies Named).f?.(4),x.both());print((x as any).g?.(next()),(<any>x)!.g?.(next()),(x satisfies Named).g?.(next()),(x as any).g?.(...[next()]),(none as Named|null)?.f?.(next()),calls);}",
    "me1 me2 me3 me4 meme\nundefined undefined undefined undefined undefined 0"
  ],
  [
    "logical-types",
    "syntax/BinaryExpression",
    "function optional(x:{n:number}|undefined){const v:{n:number}=x||{n:4};return v.n;}function and(x:{n:number}|undefined){const v:undefined|number=x&&x.n;return v;}function flag(x:boolean){const v:true|number=x||3;return v;}export function main(){print(optional(undefined),optional({n:2}),and(undefined),and({n:5}),flag(false),flag(true));}",
    "4 2 undefined 5 3 true"
  ],
  [
    "nullish",
    "syntax/BinaryExpression",
    "function f(x:number|undefined){return x??4;}export function main(){print(f(undefined),f(0));}",
    "4 0"
  ],
  [
    "class",
    "syntax/ClassDeclaration",
    "class A{x=3;get(){return this.x;}}export function main(){print(new A().get());}",
    "3"
  ],
  [
    "class-extends-error",
    "syntax/HeritageClause",
    'class E extends Error{code=7;}class F extends E{constructor(m:string){super(m);}}export function main(){try{throw new F("boom");}catch(e){if(e instanceof Error)print(e.message,(e as E).code,String(e));}}',
    "boom 7 Error: boom"
  ],
  [
    "class-instanceof",
    "syntax/BinaryExpression",
    "class K{n=1;}class D extends K{m=2;}class S{static one=new S();}class E extends Error{}const A=class{};export function main(){const k=new K(),d=new D(),x:any={n:1};print(k instanceof K,d instanceof K,d instanceof D,k instanceof D,x instanceof K,S.one instanceof S,new E() instanceof E,new A() instanceof A,Object.keys(K).length);}",
    "true true true false false true true true 0"
  ],
  [
    "instanceof-constrained-union",
    "syntax/BinaryExpression",
    'class K{n=2;}class D extends K{m=4;}function keep<T extends K>(v:T|string){if(v instanceof K){const item:T=v;return item.n;}return v.length;}export function main(){print(keep(new D()),keep("abc"));}',
    "2 3"
  ],
  [
    "instanceof-symbol-method",
    "syntax/BinaryExpression",
    "const target={key:3,[Symbol.hasInstance](x:any){return x.key===this.key;}};export function main(){print({key:3} instanceof target,{key:4} instanceof target);}",
    "true false"
  ],
  [
    "class-instanceof-narrowing",
    "syntax/BinaryExpression",
    'class K{n=1;}class D extends K{m=2;}class Q{q=3;}class B<T>{v:T;constructor(v:T){this.v=v;}}class E extends Error{code=7;}function f(u:K|string):number{if(u instanceof D)return u.m;if(u instanceof K)return u.n;return u.length;}function g(u:D|Q):number{if(!(u instanceof D))return u.q;return u.m;}function h(e:unknown):number{return e instanceof D?e.m:-1;}function k(x:B<number>|string):number{return x instanceof B?x.v+1:x.length;}function c():number{try{throw new E("x");}catch(e){if(e instanceof E)return e.code;}return 0;}export function main(){print(f(new D()),f(new K()),f("abc"),g(new D()),g(new Q()),h(new D()),h(0),k(new B(4)),k("ab"),c());}',
    "2 1 3 2 3 2 -1 5 2 7"
  ],
  [
    "exception",
    "syntax/TryStatement",
    'export function main(){try{throw 4;}catch(e){if(typeof e==="number")print(e);}}',
    "4"
  ],
  [
    "enum",
    "syntax/EnumDeclaration",
    "enum A{One=1,Two}export function main(){print(A.Two);}",
    "2"
  ],
  [
    "generic",
    "syntax/TypeParameter",
    "function f<T>(x:T):T{return x;}export function main(){print(f(3));}",
    "3"
  ],
  [
    "satisfies",
    "syntax/SatisfiesExpression",
    "export function main(){const x={n:3} satisfies {n:number};print(x.n);}",
    "3"
  ],
  [
    "predicate-refinement",
    "syntax/TypePredicate",
    'interface Named{name:string}function object(x:unknown):x is Record<string,unknown>{return x!==null&&typeof x==="object";}function named(x:unknown):x is Named{return object(x)&&typeof x.name==="string";}function number(x:unknown):x is number{return typeof x==="number";}function take(x:{name:string}){return x.name;}function read(x:unknown){if(!named(x)||!object(x)||!number(x.count))return "bad";return take(x)+x.count;}export function main(){print(read({name:"a",count:2}),read({name:"a",count:"bad"}));}',
    "a2 bad"
  ],
  [
    "guard-alternatives",
    "syntax/TypePredicate",
    'function object(x:unknown):x is Record<string,unknown>{return x!==null&&typeof x==="object"&&!Array.isArray(x);}function read(x:unknown){if(!Array.isArray(x)&&!object(x))return "bad";const key="n";return String(Array.isArray(x)?x[0]:x[key]);}function typed(x:number[]|{n:string}){if(Array.isArray(x))return String(x[0]);return x.n;}export function main(){print(read([3]),read({n:4}),read(null),typed([5]),typed({n:"six"}));}',
    "3 4 bad 5 six"
  ],
  [
    "interface",
    "syntax/InterfaceDeclaration",
    "interface A{x:number}export function main(){const a:A={x:3};print(a.x);}",
    "3"
  ],
  [
    "callback-object-return",
    "syntax/ArrowFunction",
    'interface Target{write:(key:string)=>string}function invoke(cb:(ok:boolean)=>Target|undefined){return cb(true);}function load(ok:boolean):string|undefined{if(!ok)return;return "ok";}export function main(){const t=invoke(ok=>{if(!ok)return undefined;return {write:key=>key};});print(t?.write("yes"),load(false));}',
    "yes undefined"
  ],
  [
    "optional-undefined",
    "syntax/PropertySignature",
    'interface Reply{text?:string}function reply(text:string|undefined):Reply{return {text};}function read(value:string|undefined){return value;}export function main(){print(read(reply(undefined).text),read(reply("ok").text));}',
    "undefined ok"
  ],
  [
    "contextual-union-literals",
    "syntax/UnionType",
    'type R={ok:true;text:string}|{ok:false;code:0|1|2};function reply(ok:boolean):R{return ok?{ok:true,text:"yes"}:{ok:false,code:2};}export function main(){print(reply(true).ok,reply(false).ok);}',
    "true false"
  ],
  [
    "parameter-binding-defaults",
    "syntax/ArrayBindingPattern",
    "function point({x,y=4}={x:3}){return x+y;}function pair([a=1,b=2]){return a+b;}function join(...[n,s]:[number,string]){return s+n;}export function main(){print(point(),point({x:5,y:6}),pair([]),pair([5]),pair([4,5]),join(7,'item'));}",
    "7 11 3 7 9 item7"
  ],
  [
    "generic-key-projection",
    "syntax/TypeParameter",
    "type Data={label:string;n:number}; type Rest<T,U>=Pick<T,Exclude<keyof T,keyof U>>; function get<T,K extends keyof T>(o:Pick<T,K>, key:K):T[K]{return o[key];} export function main(){const data:Data={label:'blue',n:7};const text:Rest<Data,{n:number}>=data;print(text.label,get<Data,'n'>(data,'n'));}",
    "blue 7"
  ],
  [
    "generic-common-type",
    "syntax/TypeParameter",
    'function choose<T>(a:T,b:T,first:boolean):T{return first?a:b;}export function main(){const row=choose({x:3},{y:5},false);const tag:"a"|"b"=choose("a","b",true);print(row.x,row.y,tag,choose(7,null,false),choose(undefined,"ok",false));}',
    "undefined 5 a null ok"
  ],
  // Deprecated string members are outside the library inventory. Exercise
  // the call and method reference syntax without changing its denominator.
  [
    "run-String.fixed",
    "syntax/PropertyAccessExpression",
    'export function main(){const s="x<&>";print(s.fixed(),s.fixed.length);}',
    "<tt>x<&></tt> 0"
  ],
  [
    "run-String.substr",
    "syntax/ElementAccessExpression",
    'export function main(){const s="A😀bc";print(s["substr"](1,2),"abc".substr(-2),"abc".substr(1,-1).length,s.substr.length);}',
    "😀 bc 0 2"
  ],
  [
    "generic-union-receiver",
    "syntax/UnionType",
    "function one<T>(this:{name:string},v:T):T {print(this.name);return v;} function two<U>(this:{id:number},v:U):U {print(this.id);return v;} function choose(flag:boolean){const f:typeof one|typeof two=flag?one:two;const x={name:'red',id:42,f};const n:number=x.f(5);const s:string=x.f<string>('abc');print(n,s);} export function main(){choose(true);choose(false);}",
    "red\nred\n5 abc\n42\n42\n5 abc"
  ],
  [
    "private-inferred-slot",
    "syntax/PropertyDeclaration",
    "interface Label {} class Counter {   #count = 0;   #next() { this.#count += 1; return this.#count; }   read(p:Counter) { const n:number=p.#next(); p.#count=10; return n+p.#next(); } } function show(x:Label){return typeof x;} export function main(){const c=new Counter();const label:(v?:{})=>string=(v='demo')=>show(v);print(c.read(c),label(),label(4));}",
    "12 string number"
  ],
  [
    "union-method-receiver",
    "syntax/UnionType",
    'type A={a:string};type B={b:number};function one(this:A,n:number){return this.a+n;}function two(this:B,n:number){return this.b+n;}function read(useA:boolean){const f:typeof one|typeof two=useA?one:two;const obj={a:"blue",b:40,f};return useA?obj.f(2):obj.f!!(2);}export function main(){print(read(true),read(false));}',
    "blue2 42"
  ],
  [
    "contextual-union-members",
    "syntax/UnionType",
    "type R={ok:true;apply:(n:number)=>number}|{ok:false;error:{code:0|1}};function reply(ok:boolean):R{return ok?{ok:true,apply:n=>n+1}:{ok:false,error:{code:1}};}function read(r:R){return r.ok?r.apply(3):r.error.code;}export function main(){print(read(reply(true)),read(reply(false)));}",
    "4 1"
  ],
  [
    "string-discriminant",
    "syntax/UnionType",
    'type R={state:"ready";id:number}|{state:"error";code:number};function read(r:R){if(r.state==="ready")return r.id;else return r.code;}export function main(){print(read({state:"ready",id:7}),read({state:"error",code:3}));}',
    "7 3"
  ],
  [
    "boolean-discriminant",
    "syntax/UnionType",
    "type R={ok:true;id:number}|{ok:false;code:number};function read(r:R){if(!r.ok)return r.code;return r.id;}export function main(){print(read({ok:true,id:7}),read({ok:false,code:3}));}",
    "7 3"
  ],
  [
    "numeric-discriminant",
    "syntax/UnionType",
    "type R={tag:1;id:number}|{tag:2;code:number};function read(r:R){if(2===r.tag)return r.code;return r.id;}export function main(){print(read({tag:1,id:7}),read({tag:2,code:3}));}",
    "7 3"
  ],
  [
    "indexed-discriminant",
    "syntax/UnionType",
    'type R={tag:"ok";text:string}|{tag:"error";code:number};function read(r:R){if(r["tag"]!=="ok")return String(r.code);return r.text;}export function main(){print(read({tag:"ok",text:"yes"}),read({tag:"error",code:3}));}',
    "yes 3"
  ],
  [
    "union-valued-discriminant",
    "syntax/UnionType",
    'type R={tag:"a"|"b";text:string}|{tag:"c";code:number};function read(r:R){if(r.tag==="c")return String(r.code);return r.text;}export function main(){print(read({tag:"a",text:"first"}),read({tag:"b",text:"second"}),read({tag:"c",code:3}));}',
    "first second 3"
  ],
  [
    "primitive-literal-narrowing",
    "syntax/UnionType",
    "function read(value:1|2|3){if(value!==1){const rest:2|3=value;return rest;}return value;}export function main(){print(read(1),read(2),read(3));}",
    "1 2 3"
  ],
  [
    "indexed-types",
    "syntax/IndexedAccessType",
    'interface R{habits:{id:string}[];count:number;label?:string}type Habit=R["habits"][number];type Value=R["count"|"label"];type Pair=[string,number];export function main(){const h:Habit={id:"h"};const n:Value=3;const p:Pair[0]="x";const v:Pair[number]=4;print(h.id,n,p,v);}',
    "h 3 x 4"
  ],
  [
    "type-alias",
    "syntax/TypeAliasDeclaration",
    "type A={x:number};export function main(){const a:A={x:3};print(a.x);}",
    "3"
  ],
  [
    "bigint",
    "syntax/BigIntLiteral",
    "export function main(){print(String(2n**64n));}",
    "18446744073709551616"
  ],
  [
    "array-map",
    "library/Array.map",
    'function lengths(flag:boolean){return (flag?["x"]:["yz"]).map(value=>value.length);}function text(values:number[]|string[]){return values.map(value=>String(value))[0];}export function main(){const a=[1,2].map(x=>x*2);print(a[0],a[1],lengths(true)[0],lengths(false)[0],text([3]),text(["x"]));}',
    "2 4 1 2 3 x"
  ],
  [
    "array-push",
    "library/Array.push",
    "export function main(){const a:number[]=[];a.push(2);print(a.length,a[0]);}",
    "1 2"
  ],
  [
    "array-filter",
    "library/Array.filter",
    "export function main(){print([1,2,3].filter(x=>x>1).length);}",
    "2"
  ],
  [
    "array-reduce",
    "library/Array.reduce",
    "export function main(){print([1,2,3].reduce((a,b)=>a+b,0));}",
    "6"
  ],
  [
    "array-join",
    "library/Array.join",
    'export function main(){print([1,2,3].join(","));}',
    "1,2,3"
  ],
  [
    "string-utf16",
    "library/String.length",
    'export function main(){print("😀花".length,"😀".charCodeAt(0));}',
    "3 55357"
  ],
  [
    "string-slice",
    "library/String.slice",
    'export function main(){print("abcd".slice(-2));}',
    "cd"
  ],
  [
    "string-includes",
    "library/String.includes",
    'export function main(){print("abcd".includes("bc"));}',
    "true"
  ],
  [
    "string-startsWith",
    "library/String.startsWith",
    'export function main(){print("abcd".startsWith("ab"));}',
    "true"
  ],
  [
    "object-keys",
    "library/ObjectConstructor.keys",
    "export function main(){print(Object.keys({a:1,b:2}).length);}",
    "2"
  ],
  [
    "math-floor",
    "library/Math.floor",
    "export function main(){print(Math.floor(-1.5));}",
    "-2"
  ],
  [
    "math-sin",
    "library/Math.sin",
    "export function main(){const f=Math.sin;print(f(0),1/f(-0),Math.abs(f(1)-0.8414709848078965)<1e-14,f(Infinity)!==f(Infinity),f(NaN)!==f(NaN));}",
    "0 -Infinity true true true"
  ],
  [
    "math-cos",
    "library/Math.cos",
    "export function main(){const f=Math.cos;print(f(0),f(-0),Math.abs(f(1)-0.5403023058681398)<1e-14,f(Infinity)!==f(Infinity),f(NaN)!==f(NaN));}",
    "1 1 true true true"
  ],
  [
    "json-roundtrip",
    "library/JSON.parse",
    "export function main(){const x=JSON.parse(JSON.stringify({a:3}));print(x.a);}",
    "3"
  ],
  [
    "map",
    "library/Map",
    'export function main(){const m=new Map<string,number>();m.set("x",3);print(m.get("x"));}',
    "3"
  ],
  [
    "set",
    "library/Set",
    "export function main(){const s=new Set([1,1,2]);print(s.size);}",
    "2"
  ],
  [
    "regexp",
    "syntax/RegularExpressionLiteral",
    'export function main(){print(/^a+$/.test("aaa"));}',
    "true"
  ],
  [
    "conditional-empty-array-dynamic-branch",
    "syntax/ConditionalExpression",
    "function untyped(text:string):any{return [text.length,33];} export function main(){const text:string='ab';const bytes=text===''?[]:untyped(text);const flags=text!==''?untyped(text):[];print(bytes[1],bytes.length,flags[0]);}",
    "33 2 2"
  ]
] as const;

export const errors = [
  [
    "optional-generic-return",
    "syntax/TypeReference",
    "function project<T>(x:T){const y:Partial<T>=x;return y;} const p=project({x:1});const n:number=p.x;",
    "TS2322"
  ],
  [
    "readonly-generic-return",
    "syntax/TypeReference",
    "function view<T>(x:T){const y:Readonly<Partial<T>>=x;return y;}const p=view({x:1});p.x=3;",
    "TS2540"
  ],
  [
    "generic-presence-required",
    "syntax/TypeParameter",
    "function convert<T>(a:Partial<Readonly<T>>){const b:Readonly<T>=a;return b;}",
    "TS2322"
  ],
  [
    "generic-required-member",
    "syntax/TypeParameter",
    "function requireAll<T>(source:T){const out:Required<T>=source;return out;}",
    "TS2322"
  ],
  [
    "evolving-binding-assignment",
    "syntax/VariableDeclaration",
    "function test(){let v;v=2;const s:string=v;}",
    "TS2322"
  ],
  [
    "redeclare-union-subtype",
    "syntax/UnionType",
    "interface Base{id:number}interface Child extends Base{tag:string}var data:Base;var data:Base|Child;",
    "TS2403"
  ],
  [
    "assert-nested-required-fields",
    "syntax/AsExpression",
    "declare const obj:{x:{z:number}};const y=obj as {x:{},id:number};",
    "TS2352"
  ],
  [
    "union-index-key",
    "syntax/UnionType",
    "declare const items:{[n:number]:string}|{[n:number]:number};const invalid=items['bad'];",
    "TS7015"
  ],
  [
    "union-index-key-domains",
    "syntax/UnionType",
    "declare const items:{[n:number]:string}|{[s:string]:number};const invalid=items[0];",
    "TS7053"
  ],
  [
    "union-index-result",
    "syntax/UnionType",
    "declare const items:{[n:number]:string}|{[n:number]:number};declare const i:number;const value:number=items[i];",
    "TS2322"
  ],
  [
    "union-readonly-index-member",
    "syntax/UnionType",
    "declare const obj:{x:number}|{readonly [s:string]:string};obj.x='value';",
    "TS2540"
  ],
  [
    "disjoint-weak-intersection",
    "syntax/IntersectionType",
    "interface Opt{z?:boolean} declare const xy:{x:string}&{y:number};const opt:Opt=xy;",
    "TS2559"
  ],
  [
    "break-without-assignment",
    "syntax/WhileStatement",
    "function run(flag:boolean){let x:string;while(true){if(flag)break;x='ok';break;}return x;}",
    "TS2454"
  ],
  [
    "callback-input-direction",
    "syntax/MethodSignature",
    "interface EventSourceLike<T>{listen(cb:(x:T)=>void):void} declare const wide:EventSourceLike<unknown>;const narrow:EventSourceLike<string>=wide;",
    "TS2322"
  ],
  [
    "overloaded-union-context",
    "syntax/UnionType",
    "interface Single{(x:number):string} interface Multi{(x:number):string;(x:string,y:boolean):number} const f: Single | Multi = x=>'ok';",
    "TS7006"
  ],
  [
    "readonly-tuple-index",
    "syntax/TupleType",
    "const pair:Readonly<[string,number]>=['a',2];pair[0]='b';",
    "TS2540"
  ],
  [
    "readonly-optional-delete",
    "syntax/DeleteExpression",
    "const obj:Readonly<{a?:string}>={};delete obj.a;",
    "TS2704"
  ],
  [
    "well-known-symbol-delete",
    "syntax/DeleteExpression",
    "delete Symbol['iterator'];",
    "TS2704"
  ],
  ["symbol-constructor", "syntax/NewExpression", "new Symbol('id');", "TS7009"],
  [
    "spread-index-loss",
    "syntax/ObjectLiteralExpression",
    "declare const a:{[k:string]:number};const copy={...a,...{name:'x'}};copy['missing'];",
    "TS7053"
  ],
  [
    "spread-primitive-constraint",
    "syntax/ObjectLiteralExpression",
    "function copy<T extends number|{a:string}>(x:T){return {...x};}",
    "TS2698"
  ],
  [
    "enum-distinct-declarations",
    "syntax/EnumDeclaration",
    "enum A{X,Y} enum B{X,Y} const a:A=B.X;",
    "TS2322"
  ],
  [
    "enum-string-origin",
    "syntax/EnumDeclaration",
    "enum Label{First='one'} const item:Label='one';",
    "TS2322"
  ],
  [
    "duplicate-accessibility",
    "syntax/ClassDeclaration",
    "class Holder{private protected field=0;}",
    "TS1028"
  ],
  [
    "regexp-invalid-flag",
    "syntax/RegularExpressionLiteral",
    "const re=/abc/z;",
    "TS1499"
  ],
  [
    "tuple-numeric-missing",
    "syntax/ArrayLiteralExpression",
    "export function main(){const slots:{0:string;2:number}=['ok',false];}",
    "TS2741"
  ],
  [
    "tuple-numeric-wrong",
    "syntax/ArrayLiteralExpression",
    "export function main(){const slots:{0:string;2:number}=['ok',false,'bad'];}",
    "TS2322"
  ],
  [
    "method-parameter-disjoint",
    "syntax/ClassDeclaration",
    "class C{f(x:number):string;f(x:string){return x;}} export function main(){}",
    "TS2394"
  ],
  [
    "strict-function-property",
    "syntax/TypeLiteral",
    "type Wide={run:(x:string)=>void};declare const obj:{run(x:'ok'):void};export function main(){const target:Wide=obj;}",
    "TS2322"
  ],
  [
    "catch-skipped-initializer",
    "syntax/VariableDeclaration",
    "export function main(){try{var x=1;}catch{print(x);}}",
    "TS2454"
  ],
  [
    "unassigned-map-context",
    "syntax/CallExpression",
    "export function main(){let values:string[];values.map(v=>v.missing);}",
    "TS2339"
  ],
  [
    "computed-name-flow",
    "syntax/ClassDeclaration",
    "export function main(){let x:number;class C{[(x=1,'key')](){}}print(x);}",
    "TS2454"
  ],
  [
    "catch-unknown",
    "syntax/CatchClause",
    "export function main(){try{throw 1;}catch(e){print(e.message);}}",
    "TS18046"
  ],
  [
    "guarded-unknown-property",
    "syntax/BinaryExpression",
    "function f(o:object){if('id' in o){const n:number=o.id;}}export function main(){}",
    "TS2322"
  ],
  [
    "generic-undefined-initializer",
    "syntax/FunctionDeclaration",
    "function f<T>(x:T=undefined){return x;}export function main(){}",
    "TS2322"
  ],
  [
    "jsdoc-dot-generic",
    "syntax/VariableDeclaration",
    "export function main(){let xs:Array.<number>=[1];}",
    "TS8020"
  ],
  [
    "jsdoc-prefix-type",
    "syntax/FunctionDeclaration",
    "function f(x:?string){}export function main(){}",
    "TS17020"
  ],
  [
    "jsdoc-suffix-type",
    "syntax/VariableDeclaration",
    "export function main(){let n:number! = 3;}",
    "TS17019"
  ],
  [
    "number-parts-invalid-input",
    "syntax/CallExpression",
    "export function main(){new Intl.NumberFormat('en-US').formatToParts('invalid');}",
    "TS2769"
  ],
  [
    "tuple-parameter-type",
    "syntax/FunctionDeclaration",
    "function f([x,y='a']=[1]){} export function main(){f([1,2]);}",
    "TS2322"
  ],
  [
    "tuple-parameter-implicit-any",
    "syntax/FunctionDeclaration",
    "function f([x,y]=[0]){} export function main(){}",
    "TS7031"
  ],
  [
    "parameter-same-name",
    "syntax/FunctionDeclaration",
    "function f(a:number,a:string){} export function main(){}",
    "TS2300"
  ],
  [
    "function-same-implementation",
    "syntax/FunctionDeclaration",
    "function f(){} function f(){} export function main(){}",
    "TS2393"
  ],
  [
    "getter-fallthrough",
    "syntax/ClassDeclaration",
    "class A {get item(){while(true){if(Math.random())break;}}}export function main(){}",
    "TS2378"
  ],
  [
    "getter-nested-function",
    "syntax/ClassDeclaration",
    "class A {get item(){function f(){return 1;}}}export function main(){}",
    "TS2378"
  ],
  [
    "super-call-in-static",
    "syntax/ClassDeclaration",
    "class A {} class B extends A {static v=super();} export function main(){}",
    "TS2337"
  ],
  [
    "parameter-decorated-this",
    "syntax/FunctionDeclaration",
    "declare const d:any;function f(@d() this: {}){} export function main(){}",
    "TS1433"
  ],
  [
    "signature-parameter-type-name",
    "syntax/TypeAliasDeclaration",
    "type MapValue=<T>(T)=>T;export function main(){}",
    "TS7051"
  ],
  [
    "signature-parameter-value-name",
    "syntax/TypeAliasDeclaration",
    "const x=1;type F=(x)=>number;export function main(){}",
    "TS7006"
  ],
  [
    "class-instance-static",
    "syntax/ClassDeclaration",
    "class Base{static run(){}}class Child extends Base{}export function main(){new Child().run();}",
    "TS2576"
  ],
  [
    "namespace-rest-excluded",
    "syntax/ModuleDeclaration",
    "declare namespace N{export const {['k']: key,...rest}: {k:string,m:number};}export function main(){print(N.rest.k);}",
    "TS2339"
  ],
  [
    "namespace-tail-type",
    "syntax/ModuleDeclaration",
    "declare namespace N{export const [head,...tail]:[number,string,boolean];}export function main(){const n:boolean=N.tail[0];}",
    "TS2322"
  ],
  [
    "binding-nonzero-index",
    "syntax/ObjectBindingPattern",
    "export function main(){const {1:x}=['text',4];const n:number=x;}",
    "TS2322"
  ],
  [
    "binding-extra-property",
    "syntax/ObjectBindingPattern",
    "export function main(){const {x:{a}}={x:{a:1,b:2}};}",
    "TS2353"
  ],
  [
    "assignment-extra-property",
    "syntax/ObjectBindingPattern",
    "export function main(){let a=1;({a}={a:1,b:2});}",
    "TS2353"
  ],
  [
    "protected-unrelated",
    "syntax/ClassDeclaration",
    "class Base{protected n=1;}interface I extends Base{}class Other implements I{n=1;}export function main(){}",
    "TS2420"
  ],
  [
    "protected-hidden",
    "syntax/ClassDeclaration",
    "class Base{protected n=1;}class Other extends Base{}const value:{n:number}=new Other();export function main(){}",
    "TS2322"
  ],
  [
    "class-static-type-parameter",
    "syntax/ClassDeclaration",
    "type T=number;class C<T>{static field:T;static f(x:T):T{return x;}}export function main(){}",
    "TS2302"
  ],
  [
    "computed-class-self",
    "syntax/ClassDeclaration",
    "class A{static key='x';get [A.key](){return 1;}set [A.key](v:number){}}export function main(){}",
    "TS2449"
  ],
  [
    "computed-setter-type",
    "syntax/ClassDeclaration",
    "const k={p:'x'} as const;class A{get [k.p](){return 1;}set [k.p](v){const s:string=v;}}export function main(){}",
    "TS2322"
  ],
  [
    "regexp-malformed-unicode",
    "syntax/RegularExpressionLiteral",
    "export function main(){print(/\\u{g}\\u{h}/u);}",
    "TS1125"
  ],
  [
    "regexp-reversed-escapes",
    "syntax/RegularExpressionLiteral",
    "export function main(){print(/[\\u{7a}-\\u{61}]/u);}",
    "TS1517"
  ],
  [
    "regexp-open-group",
    "syntax/RegularExpressionLiteral",
    "export function main(){print(/(/);}",
    "TS1005"
  ],
  [
    "class-inherited-write",
    "syntax/PropertyDeclaration",
    "class A{constructor(readonly id:number){}}class B extends A{constructor(){super(1);this.id=2;}}export function main(){}",
    "TS2540"
  ],
  [
    "class-optional-collision",
    "syntax/PropertyDeclaration",
    "class A{x?:number;constructor(private x:number){}}export function main(){}",
    "TS2687"
  ],
  [
    "class-static-receiver",
    "syntax/ClassDeclaration",
    "class A{static n=1;static read(x: typeof A){const word:string=x.n;return word;}}export function main(){}",
    "TS2322"
  ],
  [
    "intersection-readonly",
    "syntax/IntersectionType",
    "function update(v:{readonly x:number}&{y:number}){v.x=1;}export function main(){}",
    "TS2540"
  ],
  [
    "duplicate-numeric-name",
    "syntax/TypeLiteral",
    "type Key={'1':number;1.0:string};export function main(){}",
    "TS2717"
  ],
  [
    "interface-private-access",
    "syntax/ClassDeclaration",
    "class C{#x=1;}interface I extends C{}function read(x:I){return x.#x;}export function main(){}",
    "TS18013"
  ],
  [
    "class-circular-base",
    "syntax/HeritageClause",
    "class A<T> extends B<T>{}class B<T> extends C<T>{}class C<T> extends A<T>{}export function main(){}",
    "TS2506"
  ],
  [
    "class-forward-index",
    "syntax/HeritageClause",
    "class A extends B{[Symbol.toStringTag](){return 1;}}class B{[k:symbol]:()=>string;}export function main(){}",
    "TS2411"
  ],
  [
    "class-base-function",
    "syntax/HeritageClause",
    "function make(){}class C extends make{}export function main(){}",
    "TS2507"
  ],
  [
    "class-forward-arguments",
    "syntax/HeritageClause",
    "class A{constructor(public n:number){}}const B=A;class C extends B{}class D extends C{}export function main(){print(new D('wrong').n);}",
    "TS2345"
  ],
  [
    "class-mixin-member",
    "syntax/HeritageClause",
    "type C=new(...args:any[])=>{};function mix<T extends C>(Base:T){return class extends Base{ok=true;};}class A{n=1;}const B=mix(A);export function main(){const s:string=new B().n;print(s);}",
    "TS2322"
  ],
  [
    "array-before-inference",
    "syntax/ArrayLiteralExpression",
    "export function main(){const data=[];print([...data]);}",
    "TS7034"
  ],
  [
    "array-branch-union",
    "syntax/IfStatement",
    "function mixed(flag:boolean){const a=[];if(flag)a.push(1);else a.unshift('x');const n:number=a[0];return n;}export function main(){print(mixed(true));}",
    "TS2322"
  ],
  [
    "array-indexed-write",
    "syntax/ElementAccessExpression",
    "export function main(){const a=[];a[0]=true;const wrong:string=a[0];print(wrong);}",
    "TS2322"
  ],
  [
    "array-invalid-index-type",
    "syntax/ElementAccessExpression",
    "export function main(){const items=[1];print(items[undefined]);}",
    "TS2538"
  ],
  [
    "missing-shorthand",
    "syntax/ShorthandPropertyAssignment",
    "export function main(){print({missing});}",
    "TS18004"
  ],
  [
    "missing-assignment-shorthand",
    "syntax/ShorthandPropertyAssignment",
    "export function main(){({absent}={absent:1});}",
    "TS18004"
  ],
  [
    "early-static-write",
    "syntax/ClassStaticBlockDeclaration",
    "class A {static {value=1;}} let value:number;export function main(){print(A);}",
    "TS2448"
  ],
  [
    "recursive-return-expression",
    "syntax/ArrowFunction",
    "export function main(){const call=(x:number)=>x?call(x-1):1;print(call(2));}",
    "TS7023"
  ],
  [
    "circular-type-query",
    "syntax/TypeQuery",
    "export function main(){let values:Array<typeof values>;}",
    "TS2502"
  ],
  [
    "self-initializer",
    "syntax/VariableDeclaration",
    "export function main(){var item={item};print(item);}",
    "TS7022"
  ],
  [
    "symbol-implicit-addition",
    "syntax/BinaryExpression",
    "export function main(){let text='';const key=Symbol('x');text+=key;print(text);}",
    "TS2469"
  ],
  [
    "symbol-template-substitution",
    "syntax/TemplateExpression",
    "export function main(){const key=Symbol('x');print(`key=${key}`);}",
    "TS2731"
  ],
  [
    "invalid-getter-key",
    "syntax/ComputedPropertyName",
    "export function main(){const item={get [Symbol.for](){return 1;}};print(item);}",
    "TS2464"
  ],
  [
    "function-as-index",
    "syntax/ElementAccessExpression",
    "export function main(){const item:{[key:string]:number}={x:1};print(item[Symbol.for]);}",
    "TS2538"
  ],
  [
    "missing-tuple-argument",
    "syntax/ArrayBindingPattern",
    "function join(...[n,s]:[number,string]){return s+n;}export function main(){print(join(2));}",
    "TS2554"
  ],
  [
    "wrong-binding-default-type",
    "syntax/ObjectBindingPattern",
    "function point({x,y=4}={x:3}){return x+y;}export function main(){print(point({x:3,y:'bad'}));}",
    "TS2322"
  ],
  [
    "incompatible-key-projection",
    "syntax/TypeParameter",
    "type Invalid<T,U>=Pick<T,keyof U>;export function main(){print(1);}",
    "TS2344"
  ],
  [
    "optional-number-index",
    "syntax/PropertySignature",
    "declare const row:{1?:string};export function main(){const items:{[index:number]:string}=row;print(items[1]);}",
    "TS2322"
  ],
  [
    "private-inferred-result",
    "syntax/PropertyDeclaration",
    "class A { #read(){return 2;} test(p:A){const value:string=p.#read();return value;} } export function main(){const a=new A();print(a.test(a));}",
    "TS2322"
  ],
  [
    "generic-union-result",
    "syntax/UnionType",
    "declare const f:(<T>(v:T)=>T)|(<U>(v:U)=>U[]);export function main(){const n:number=f(1);print(n);}",
    "TS2322"
  ],
  [
    "unbound-union-receiver",
    "syntax/UnionType",
    "function a(this:{x:string}){return this.x;}function b(this:{y:number}){return this.y;}function read(useA:boolean){const f=useA?a:b;return f();}export function main(){print(read(true));}",
    "TS2684"
  ],
  [
    "recursive-call-argument",
    "syntax/CallSignature",
    'interface Chain{(n:number):Chain;next:Chain;}declare const go:Chain;export function main(){go(1).next("two");}',
    "TS2345"
  ],
  [
    "type-mismatch",
    "syntax/TypeReference",
    'type N=number;export function main(){const x:N="wrong";print(x);}',
    "TS2322"
  ],
  [
    "indexed-missing",
    "syntax/IndexedAccessType",
    'type R={n:number};type Bad=R["missing"];export function main(){const b:Bad=3;print(b);}',
    "TS2339"
  ],
  [
    "missing-property",
    "syntax/PropertyAccessExpression",
    "export function main(){const x={n:1};print(x.missing);}",
    "TS2339"
  ],
  [
    "optional-wrong-type",
    "syntax/PropertySignature",
    "interface Reply{text?:string}export function main(){const reply:Reply={text:null};print(reply);}",
    "TS2322"
  ],
  [
    "logical-unsafe",
    "syntax/BinaryExpression",
    "function f(x:number|undefined){const n:number=x&&3;return n;}export function main(){print(f(undefined));}",
    "TS2322"
  ],
  [
    "strict-null",
    "syntax/TypeReference",
    "type A={n:number};function f(x:A|undefined){return x.n;}export function main(){print(f(undefined));}",
    "TS18048"
  ],
  [
    "interface-index",
    "syntax/InterfaceDeclaration",
    'interface Named{name:string}export function main(){const named:Named={name:"x"};const indexed:Record<string,unknown>=named;print(indexed);}',
    "TS2322"
  ],
  [
    "predicate-keeps-shape",
    "syntax/TypePredicate",
    'function named(x:unknown):x is {name:string}{return typeof x==="object"&&x!==null;}function object(x:unknown):x is Record<string,unknown>{return typeof x==="object"&&x!==null;}function read(x:unknown){if(named(x)&&object(x))return x.missing;return 0;}export function main(){print(read({name:"x"}));}',
    "TS2339"
  ],
  [
    "array-guard-type",
    "library/ArrayConstructor.isArray",
    'function read(x:string[]|number[]){if(Array.isArray(x)){const n:number=x[0];return n;}return 0;}export function main(){print(read(["x"]));}',
    "TS2322"
  ],
  [
    "union-array-push",
    "library/Array.push",
    'function append(values:number[]|string[]){values.push(3);}export function main(){append(["x"]);}',
    "TS2345"
  ],
  [
    "union-array-callback",
    "library/Array.map",
    'function map(values:number[]|string[]){return values.map((value:number)=>value+1);}export function main(){print(map(["x"])[0]);}',
    "TS2345"
  ],
  [
    "contextual-union-invalid-literal",
    "syntax/UnionType",
    "type R={ok:true;text:string}|{ok:false;code:0|1|2};function reply():R{return {ok:false,code:3};}export function main(){print(reply());}",
    "TS2322"
  ],
  [
    "contextual-union-invalid-nested",
    "syntax/UnionType",
    "type R={ok:true;text:string}|{ok:false;error:{code:0|1}};function reply():R{return {ok:false,error:{code:2}};}export function main(){print(reply());}",
    "TS2322"
  ],
  [
    "union-object-widening",
    "syntax/UnionType",
    "type R={ok:true;text:string}|{ok:false;code:0|1|2};export function main(){const value={ok:false,code:2};const reply:R=value;print(reply);}",
    "TS2322"
  ],
  [
    "discriminant-wrong-branch",
    "syntax/UnionType",
    'type R={state:"ready";id:number}|{state:"error";code:number};function read(r:R){if(r.state==="ready")return r.code;return 0;}export function main(){print(read({state:"ready",id:7}));}',
    "TS2339"
  ],
  [
    "broad-tag-keeps-branch",
    "syntax/UnionType",
    'type R={tag:string;text:string}|{tag:"ready";id:number};function read(r:R){if(r.tag==="ready")return r.id;return 0;}export function main(){print(read({tag:"ready",text:"x"}));}',
    "TS2339"
  ],
  [
    "truthy-mixed-tags",
    "syntax/UnionType",
    'type R={tag:"text";text:string}|{tag:true;id:number};function read(r:R){if(r.tag)return r.id;return 0;}export function main(){print(read({tag:"text",text:"x"}));}',
    "TS2339"
  ],
  [
    "union-valued-tag-keeps-branch",
    "syntax/UnionType",
    'type R={tag:"a"|"b";text:string}|{tag:"a";id:number};function read(r:R){if(r.tag==="a")return r.id;return 0;}export function main(){print(read({tag:"a",text:"x"}));}',
    "TS2339"
  ],
  [
    "instanceof-primitive-union",
    "syntax/BinaryExpression",
    "class K{}function test(x:number|string){return x instanceof K;}export function main(){print(test(1));}",
    "TS2358"
  ],
  [
    "instanceof-non-callable-target",
    "syntax/BinaryExpression",
    "function test(value:unknown, Date:{}){return value instanceof Date;}export function main(){print(test({},{}));}",
    "TS2359"
  ],
  [
    "instanceof-base-keeps-subclass-members",
    "syntax/BinaryExpression",
    "class K{n=1;}class D extends K{m=2;}function read(u:K|string){if(u instanceof K)return u.m;return 0;}export function main(){print(read(new D()));}",
    "TS2339"
  ],
  [
    "instanceof-false-branch-drops-class",
    "syntax/BinaryExpression",
    "class K{n=1;}function read(u:K|string){if(u instanceof K)return 0;return u.n;}export function main(){print(read(new K()));}",
    "TS2339"
  ]
] as const;
