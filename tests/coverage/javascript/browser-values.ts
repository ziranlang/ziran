import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function browserValues(p: Probes) {
  const browser = browserProbes(p);
  numericValues(browser);
  exceptions(browser);
}

function numericValues({ run }: ReturnType<typeof browserProbes>) {
  // Check conversion and serialization before and after mutation. Unit spelling
  // can differ between the factory, the unit property and the serialized value.
  const units = `
number percent cap ch em ex ic lh rcap rch rem rex ric rlh vw vh vi vb vmin
vmax svw svh svi svb svmin svmax lvw lvh lvi lvb lvmin lvmax dvw dvh dvi dvb
dvmin dvmax cqw cqh cqi cqb cqmin cqmax cm mm Q pt pc px deg grad rad turn s
ms Hz kHz dpi dpcm dppx fr
`
    .trim()
    .split(/\s+/);
  for (const key of units) {
    run(
      "CSS." + key,
      `const a=CSS.${key}(-2.5);print(a instanceof CSSUnitValue,a.unit,a.value,String(a));a.value=4;print(a.value,String(a),a===CSS.${key}(4));`
    );
  }
  run(
    "CSS",
    `print(typeof CSS,window.CSS===CSS,Object.prototype.toString.call(CSS),typeof CSS.escape,typeof CSS.supports);
     for(const key of ['in','x']){const f=Reflect.get(CSS,key);print(f.name,f.length,String(Reflect.apply(f,null,[1.5])));try{Reflect.construct(f,[2])}catch(e){print(e instanceof TypeError)}}`
  );
  run(
    "CSSUnitValue",
    `const a=new CSSUnitValue(1.5,'PX');print(a instanceof CSSNumericValue,a.value,a.unit,String(a));try{new CSSUnitValue(1,'nonsense')}catch(e){print(e instanceof TypeError)}
     for(const unit of ['kHZ','Q','%','NUMBER',' px','px ','PX\\0junk'])try{const v=new CSSUnitValue(3,unit);print(v.unit,String(v))}catch(e){print(e instanceof TypeError)}
     const order:string[]=[];const n={valueOf(){order.push('n');return 2}};const u={toString(){order.push('u');return 'cm'}};
     print(String(Reflect.construct(CSSUnitValue,[n,u])),order.join());order.length=0;
     try{Reflect.construct(CSSUnitValue,[NaN,u])}catch(e){print(e instanceof TypeError,order.length)}`
  );
  run(
    "CSSUnitValue.prototype",
    `print(Object.getPrototypeOf(CSS.px(1))===CSSUnitValue.prototype,CSSUnitValue.prototype.constructor===CSSUnitValue);
     const get=Object.getOwnPropertyDescriptor(CSSUnitValue.prototype,'value')!.get!;
     try{get.call(Object.create(CSSUnitValue.prototype))}catch(e){print(e instanceof TypeError)}
     print(CSSUnitValue.length,Object.keys(CSS.px(3)).length);`
  );
  run(
    "CSSUnitValue.unit",
    `const a=CSS.ms(0);print(a.unit,Reflect.set(a,'unit','s'),a.unit);`
  );
  run(
    "CSSUnitValue.value",
    `const a=CSS.ms(-123);a.value=0.5;print(a.value,String(a));try{a.value=Infinity}catch(e){print(e instanceof TypeError)}print(a.value);
     for(const v of [1n,Object(1n),{valueOf(){return 2n}},NaN,Symbol()])try{Reflect.set(a,'value',v)}catch(e){print(e instanceof TypeError,a.value)}
     a.value=-0;print(Object.is(a.value,-0),String(a));`
  );
  run(
    "CSSNumericValue",
    `print(CSS.px(7) instanceof CSSNumericValue,CSS.px(7) instanceof CSSStyleValue);`
  );
  run(
    "CSSNumericValue.prototype",
    `print(Object.getPrototypeOf(CSSUnitValue.prototype)===CSSNumericValue.prototype);`
  );
  run(
    "CSSStyleValue",
    `print(new CSSUnitValue(1,'ms') instanceof CSSStyleValue, CSSStyleValue.name);`
  );
  run(
    "CSSStyleValue.prototype",
    `print(Object.getPrototypeOf(CSSNumericValue.prototype)===CSSStyleValue.prototype);`
  );
  run(
    "CSSStyleValue.toString",
    `print(CSSStyleValue.prototype.toString.call(CSS.percent(42.25)),String(CSS.number(2)));
     for(const n of [1/3,1e-7,1500000,Number.MIN_VALUE])print(String(CSS.px(n)));
     try{CSSStyleValue.prototype.toString.call({})}catch(e){print(e instanceof TypeError)}`
  );
}

function exceptions({ run }: ReturnType<typeof browserProbes>) {
  // Compare constants on both the constructor and instances. Removed legacy
  // names still have constants, but the name-to-code mapping is independent.
  const errors = `
INDEX_SIZE_ERR DOMSTRING_SIZE_ERR HIERARCHY_REQUEST_ERR WRONG_DOCUMENT_ERR
INVALID_CHARACTER_ERR NO_DATA_ALLOWED_ERR NO_MODIFICATION_ALLOWED_ERR
NOT_FOUND_ERR NOT_SUPPORTED_ERR INUSE_ATTRIBUTE_ERR INVALID_STATE_ERR
SYNTAX_ERR INVALID_MODIFICATION_ERR NAMESPACE_ERR INVALID_ACCESS_ERR
VALIDATION_ERR TYPE_MISMATCH_ERR SECURITY_ERR NETWORK_ERR ABORT_ERR
URL_MISMATCH_ERR QUOTA_EXCEEDED_ERR TIMEOUT_ERR INVALID_NODE_TYPE_ERR
DATA_CLONE_ERR
`
    .trim()
    .split(/\s+/);
  for (const k of errors) {
    run(
      "DOMException." + k,
      `const d=Object.getOwnPropertyDescriptor(DOMException,"${k}")!;print(DOMException.${k},new DOMException().${k},d.enumerable,d.writable,d.configurable);`
    );
  }
  run(
    "DOMException",
    `const e=new DOMException();print(e instanceof Error,e instanceof DOMException,e.name,e.message,e.code,String(e));
     for(const args of [[undefined,undefined],[null,null],['text',''],[Symbol(),null],['',Symbol()]])try{const v=Reflect.construct(DOMException,args);print(v.name,v.message,v.code,String(v))}catch(e){print(e instanceof TypeError)}`
  );
  run(
    "DOMException.prototype",
    `const e=new DOMException('halt','AbortError');print(Object.getPrototypeOf(e)===DOMException.prototype,Object.getPrototypeOf(DOMException.prototype)===Error.prototype,Object.prototype.toString.call(e));
     print(Object.getPrototypeOf(DOMException)===Function.prototype,Object.getOwnPropertyNames(e).length);
     for(const k of ['name','message','code']){const d=Object.getOwnPropertyDescriptor(DOMException.prototype,k)!;print(d.enumerable,d.configurable,typeof d.set);try{d.get!.call({})}catch(e){print(e instanceof TypeError)}}`
  );
  run(
    "DOMException.code",
    `for(const name of ['IndexSizeError','DOMStringSizeError','NoDataAllowedError','ValidationError','DataCloneError','SyntaxError','AbortError','AbortError\\0','URLMismatchError','InvalidNodeTypeError','NotAllowedError','TypeError','Custom'])print(new DOMException('',name).code);`
  );
  run(
    "DOMException.message",
    `const e=new DOMException('halt','AbortError');print(e.message,Reflect.set(e,'message','new'),String(e));`
  );
  run(
    "DOMException.name",
    `try{document.querySelector('[')}catch(e){if(e instanceof DOMException)print(e.name,e.code,e instanceof SyntaxError);else print('wrong error');}
     try{JSON.parse('[')}catch(e){print(e instanceof SyntaxError,e instanceof DOMException)}`
  );
}
