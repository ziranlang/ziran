import type { secureBrowser } from "./secure-browser.ts";

// These overloads inherit EventTarget's receiver rules. Borrow each operation
// across realms and dispatch its typed event on a genuine EventTarget. This
// does not require opening a payment sheet or obtaining a GPU adapter.
export function platformListeners({ run }: ReturnType<typeof secureBrowser>) {
  function listeners(owner: string, type: string, create: string, inspect: string) {
    const start = `const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);
try{const child=frame.contentWindow as Window & typeof globalThis;
const proto=child.${owner}.prototype;
const receiver=new window.EventTarget();
const event:${owner}EventMap['${type}']=${create};
let count=0;const listener=(e:Event)=>{count++;print(e===event,e.currentTarget===receiver);};`;
    const end = `}finally{frame.remove();}`;
    run(
      owner + ".addEventListener",
      start +
        `
Reflect.apply(proto.addEventListener,receiver,[event.type,listener,{once:true}]);
receiver.dispatchEvent(event);receiver.dispatchEvent(event);print(count);
try{Reflect.apply(proto.addEventListener,proto,[event.type,listener]);}catch(e){print(e instanceof child.TypeError);}` +
        end
    );
    run(
      owner + ".removeEventListener",
      start +
        `
receiver.addEventListener(event.type,listener,true);
Reflect.apply(proto.removeEventListener,receiver,[event.type,listener,false]);receiver.dispatchEvent(event);
Reflect.apply(proto.removeEventListener,receiver,[event.type,listener,true]);receiver.dispatchEvent(event);print(count);
try{Reflect.apply(proto.removeEventListener,proto,[event.type,listener]);}catch(e){print(e instanceof child.TypeError);}` +
        end
    );
    run(
      owner + "EventMap." + type,
      start +
        `
const observe=(e:${owner}EventMap['${type}'])=>{listener(e);print(e.type,e.target===receiver,e.isTrusted);${inspect}};
Reflect.apply(proto.addEventListener,receiver,['${type}',observe]);
receiver.dispatchEvent(new child.Event('unrelated'));receiver.dispatchEvent(event);print(count);` +
        end
    );
  }
  listeners(
    "PaymentResponse",
    "payerdetailchange",
    `new child.PaymentRequestUpdateEvent('payerdetailchange')`,
    `print(e instanceof child.PaymentRequestUpdateEvent);try{e.updateWith({});}catch(error){print((error as Error).name);}`
  );
  listeners(
    "GPUDevice",
    "uncapturederror",
    `new child.GPUUncapturedErrorEvent('uncapturederror',{error:new child.GPUValidationError('invalid binding')})`,
    `print(e.error instanceof child.GPUValidationError,e.error.message);`
  );
}
