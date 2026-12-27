import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Construct synthetic events without navigating, opening connections or reading
// device sensors. Check the event fields separately from dictionary conversion.
export function events(p: Probes) {
  const { run, group } = browserProbes(p);
  const fields: Record<string, Record<string, string>> = {
    CloseEvent: { code: "1001", reason: '"away"', wasClean: "true" },
    HashChangeEvent: { oldURL: '"about:blank#before"', newURL: '"about:blank#after"' },
    PageTransitionEvent: { persisted: "true" },
    PopStateEvent: { state: '"entry"', hasUAVisualTransition: "true" },
    StorageEvent: {
      key: '"draft"',
      oldValue: '"saved"',
      newValue: '"edited"',
      url: '"about:blank"'
    }
  };
  for (const [name, members] of Object.entries(fields)) {
    const ctor = `window.${name}`;
    const empty = `const e=new ${ctor}("test");`;
    run(name, empty + `print(e.type,e instanceof ${ctor},e instanceof Event);`);
    run(
      `${name}.prototype`,
      empty + `print(Object.getPrototypeOf(e)===${ctor}.prototype);`
    );
    for (const [key, value] of Object.entries(members)) {
      run(
        `${name}.${key}`,
        empty +
          `const other=new ${ctor}("example",{${key}:${value}});print(e.${key},other.${key});`
      );
      run(
        `${name}Init.${key}`,
        `const options:${name}Init={${key}:${value}};
        const e=new ${ctor}("example",options);delete options.${key};
        print(e.${key},new ${ctor}("example",options).${key});`
      );
    }
  }
  run(
    "MessageEvent.initMessageEvent",
    `const e=new window.MessageEvent("start");
    e.initMessageEvent("message",false,true,"note","origin","id",null,[]);
    print(e.type,e.cancelable,e.data,e.origin,e.lastEventId,e.ports.length);`
  );
  run(
    "StorageEvent.initStorageEvent",
    `const e=new window.StorageEvent("before");
    e.initStorageEvent("storage",true,false,"item","a","b","about:blank",null);
    print(e.type,e.bubbles,e.key,e.oldValue,e.newValue,e.url,e.storageArea);`
  );
  run(
    "EventListenerObject.handleEvent",
    `const el=document.createElement("span");let calls=0;
    const listener={handleEvent(e:Event){calls++;print(e.type,e.target===el);}};
    el.addEventListener("ping",listener);el.dispatchEvent(new Event("ping"));
    el.removeEventListener("ping",listener);el.dispatchEvent(new Event("ping"));print(calls);`
  );
  run(
    "AbortSignalEventMap.abort",
    `const c=new AbortController();let count=0;
    c.signal.addEventListener("abort",e=>{count++;print(e.type,e.target===c.signal,c.signal.aborted);});
    c.abort();c.abort();print(count);`
  );
  run(
    "ProgressEvent.target",
    `const el=document.createElement("div"),e=new ProgressEvent("progress");
    print(e.target);el.dispatchEvent(e);print(e.target===el);`
  );
  const dialog =
    'const d=document.createElement("dialog");document.body.appendChild(d);';
  group("HTMLDialogElement", dialog, {
    show: 'print(d.open);d.show();print(d.open,d.hasAttribute("open"));d.close();',
    showModal:
      'const b=document.createElement("button");d.appendChild(b);d.showModal();print(d.open,document.activeElement===b);d.close();',
    closedBy:
      'd.show();print(d.closedBy);d.close();d.showModal();print(d.closedBy);d.closedBy="any";print(d.getAttribute("closedby"));d.close();',
    close:
      'd.show();d.close("ok");print(d.open,d.returnValue);d.close("again");print(d.returnValue);',
    returnValue:
      'print(d.returnValue);d.returnValue="draft";d.show();d.close();print(d.returnValue);',
    requestClose:
      'd.showModal();d.addEventListener("cancel",e=>e.preventDefault(),{once:true});d.requestClose("first");print(d.open);d.requestClose("second");print(d.open,d.returnValue);'
  });
}
