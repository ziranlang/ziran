import type { secureBrowser } from "./secure-browser.ts";
// Inspect request construction and validation locally. No payment UI or payment network.
const input = `const amount={currency:'USD',value:'4.00'};const total={label:'Total',amount};const shipping={id:'standard',label:'Mail',amount:{currency:'USD',value:'1.00'},selected:true};const details:PaymentDetailsInit={id:'order-1',total,displayItems:[{label:'Item',amount:{currency:'USD',value:'3.00'}}],shippingOptions:[shipping]};const methods=[{supportedMethods:'basic-card'}];const options:PaymentOptions={requestShipping:true,shippingType:'delivery'};`;
const start =
  input + `const request=new window.PaymentRequest(methods,details,options);`;
const event = `const event=new window.PaymentMethodChangeEvent('paymentmethodchange',{methodName:'basic-card',methodDetails:{label:'card'}});`;

export function paymentRequests({ group, run }: ReturnType<typeof secureBrowser>) {
  group("PaymentRequest", start, {
    "": `print(request instanceof window.PaymentRequest,request instanceof window.EventTarget);`,
    prototype: `print(Object.getPrototypeOf(request)===window.PaymentRequest.prototype,request.constructor===window.PaymentRequest);`,
    id: `print(request.id,request.id===details.id);`,
    shippingAddress: `print(request.shippingAddress===null,request.shippingType);`,
    shippingOption: `print(request.shippingOption,request.shippingOption===shipping.id);`,
    shippingType: `print(request.shippingType,request.shippingType===options.shippingType);`,
    abort: `const pending=request.abort();try{await pending;}catch(e){print((e as Error).name);}`,
    canMakePayment: `const result=await request.canMakePayment();print(typeof result,result);`,
    addEventListener:
      event +
      `let count=0;request.addEventListener('paymentmethodchange',()=>count++,{once:true});request.dispatchEvent(event);request.dispatchEvent(event);print(count);`,
    removeEventListener:
      event +
      `let count=0;const listener=()=>count++;request.addEventListener('paymentmethodchange',listener);request.removeEventListener('paymentmethodchange',listener);request.dispatchEvent(event);print(count);`
  });
  for (const name of [
    "paymentmethodchange",
    "shippingaddresschange",
    "shippingoptionchange"
  ]) {
    const setup =
      start +
      (name === "paymentmethodchange"
        ? event
        : `const event=new window.PaymentRequestUpdateEvent('${name}');`);
    run(
      "PaymentRequest.on" + name,
      setup +
        `let calls=0;request.on${name}=e=>{if(e.target===request)calls++;};request.dispatchEvent(event);request.on${name}=null;request.dispatchEvent(event);print(calls);`
    );
    run(
      "PaymentRequestEventMap." + name,
      setup +
        `request.addEventListener('${name}',(e:PaymentRequestEventMap['${name}'])=>print(e.type,e.target===request,e.isTrusted),{once:true});request.dispatchEvent(event);`
    );
  }
  group("PaymentMethodChangeEvent", event, {
    "": `print(event instanceof window.PaymentMethodChangeEvent,event.type);`,
    prototype: `print(Object.getPrototypeOf(event)===window.PaymentMethodChangeEvent.prototype,event instanceof window.PaymentRequestUpdateEvent);`,
    methodDetails: `print(Reflect.get(event.methodDetails!,'label'));`,
    methodName: `print(event.methodName,new window.PaymentMethodChangeEvent('change').methodName==='');`
  });
  group("PaymentMethodChangeEventInit", event, {
    methodDetails: `print(event.methodDetails!==null,new window.PaymentMethodChangeEvent('change').methodDetails===null);`,
    methodName: `print(event.methodName,event.type);`
  });
  group(
    "PaymentRequestUpdateEvent",
    `const event=new window.PaymentRequestUpdateEvent('shippingoptionchange');`,
    {
      "": `print(event instanceof window.PaymentRequestUpdateEvent,event.type);`,
      prototype: `print(Object.getPrototypeOf(event)===window.PaymentRequestUpdateEvent.prototype,event instanceof window.Event);`,
      updateWith: `try{event.updateWith({error:'invalid'});}catch(e){print((e as Error).name,event.isTrusted);}`
    }
  );
  run(
    "PaymentDetailsInit.id",
    input +
      `const request=new window.PaymentRequest(methods,{...details,id:'different'});print(request.id);`
  );
  run(
    "PaymentDetailsInit.total",
    start +
      `print(request.id);` +
      `try{new window.PaymentRequest(methods,{total:{...total,amount:{currency:'USD',value:'-1'}}});}catch(e){print((e as Error).name);}`
  );
  group("PaymentCurrencyAmount", start + `print(request.id);`, {
    currency: `try{new window.PaymentRequest(methods,{total:{...total,amount:{...amount,currency:'US'}}});}catch(e){print((e as Error).name);}`,
    value: `try{new window.PaymentRequest(methods,{total:{...total,amount:{...amount,value:'1.2.3'}}});}catch(e){print((e as Error).name);}`
  });
  group("PaymentOptions", input, {
    shippingType: `const request=new window.PaymentRequest(methods,details,{requestShipping:true,shippingType:'pickup'});print(request.shippingType);`,
    requestShipping: `const request=new window.PaymentRequest(methods,details,{requestShipping:false});print(request.shippingType===null,request.shippingOption===null);`
  });
  for (const key of ["requestPayerName", "requestPayerEmail", "requestPayerPhone"]) {
    run(
      "PaymentOptions." + key,
      input +
        `let reads=0;const request=new window.PaymentRequest(methods,details,{get ${key}(){reads++;return true;}});print(reads,request.id);`
    );
  }
  for (const key of ["id", "selected", "label", "amount"]) {
    run(
      "PaymentShippingOption." + key,
      input +
        `let reads=0;const option={...shipping,get ${key}(){reads++;return shipping.${key};}};const request=new window.PaymentRequest(methods,{...details,shippingOptions:[option]},options);print(reads,request.shippingOption);`
    );
  }
  for (const key of ["amount", "label", "pending"]) {
    run(
      "PaymentItem." + key,
      input +
        `let reads=0;const item={...total,get ${key}(){reads++;return ${key === "pending" ? "true" : "total." + key};}};const request=new window.PaymentRequest(methods,{...details,displayItems:[item]});print(reads,request.id);`
    );
  }
  run(
    "PaymentMethodData.supportedMethods",
    start +
      `print(request.id);` +
      `try{new window.PaymentRequest([{supportedMethods:'invalid method'}],details);}catch(e){print((e as Error).name);}`
  );
  run(
    "PaymentMethodData.data",
    start +
      `print(request.id);` +
      `const data:Record<string,unknown>={};data.self=data;try{new window.PaymentRequest([{supportedMethods:'basic-card',data}],details);}catch(e){print((e as Error).name);}`
  );
  for (const key of ["displayItems", "shippingOptions", "modifiers"]) {
    run(
      "PaymentDetailsBase." + key,
      input +
        `let reads=0;const value={...details,get ${key}(){reads++;return ${key === "modifiers" ? `[{supportedMethods:'basic-card',total}]` : "details." + key};}};const request=new window.PaymentRequest(methods,value,options);print(reads,request.shippingOption);`
    );
  }
  for (const key of ["supportedMethods", "total", "additionalDisplayItems", "data"]) {
    run(
      "PaymentDetailsModifier." + key,
      input +
        `const modifier={supportedMethods:'basic-card',total,additionalDisplayItems:[total],data:{label:'method'}};let reads=0;const entry={...modifier,get ${key}(){reads++;return modifier.${key};}};const request=new window.PaymentRequest(methods,{...details,modifiers:[entry]});print(reads,request.id);`
    );
  }
}
