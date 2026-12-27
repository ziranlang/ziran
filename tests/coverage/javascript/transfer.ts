import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// All payloads are constructed within the current document. No system clipboard,
// disk files, drag gestures or external message senders are involved.
export function transfer(p: Probes) {
  const { run, group } = browserProbes(p);
  const setup = `const t=new DataTransfer(), list=t.items;
    t.setData("text/plain","first");t.setData("text/html","<b>two</b>");`;
  const file = `const f=new File(["abc"],"test.txt",{type:"text/plain",lastModified:4321});`;
  const files = setup + file + `list.add(f);const files=t.files;`;
  for (const [name, init, value] of [
    ["DataTransfer", setup, "t"],
    ["DataTransferItemList", setup, "list"],
    ["DataTransferItem", setup, "list[0]"],
    ["File", file, "f"],
    ["FileList", files, "files"]
  ]) {
    run(name, init + `print(${value} instanceof ${name},document instanceof ${name});`);
    run(
      name + ".prototype",
      init + `print(Object.getPrototypeOf(${value})===${name}.prototype);`
    );
  }
  group("DataTransfer", setup, {
    clearData: `t.clearData("text");print(list.length,t.getData("text/html"));t.clearData();print(list.length);`,
    dropEffect: `print(t.dropEffect);t.dropEffect="copy";print(t.dropEffect);`,
    effectAllowed: `print(t.effectAllowed);t.effectAllowed="move";print(t.effectAllowed);`,
    items: `print(t.items===list,list.length);t.setData("text","updated");print(list.length);`,
    types: `print(t.types.join(","));t.clearData("text/html");print(t.types.join(","));`,
    getData: `print(t.getData("TEXT"),t.getData("text/plain"),t.getData("absent")==="");`,
    setData: `t.setData("text/plain","second");print(t.getData("text"),list.length,list[0].type);`
  });
  run(
    "DataTransfer.files",
    files +
      `print(files.length,files[0]===f,t.types.join(","));
      t.clearData();print(files.length,list.length,t.types.join(","));list.clear();print(t.files.length,files.length);`
  );
  group("DataTransferItemList", setup, {
    add: `const added=list.add("{ }","Application/JSON");print(list.length,added===list[2],added!.type);
      try {list.add("again","text/plain");} catch(e){print((e as Error).name);}
      print(t.getData("text"),list.length);`,
    clear: `list.clear();print(list.length,t.types.length);`,
    length: `print(list.length);list.remove(0);print(list.length);`,
    remove: `list.remove(0);print(list[0].type,t.getData("text")==="");`,
    "[Symbol.iterator]": `const it=list[Symbol.iterator]();print(it.next().value!.type,it.next().value!.type,it.next().done);`
  });
  group("DataTransferItem", setup, {
    kind: `print(list[0].kind,list[1].kind);`,
    type: `print(list[0].type,list[1].type);`,
    webkitGetAsEntry: `print(list[0].webkitGetAsEntry()===null);`
  });
  run(
    "DataTransferItem.getAsFile",
    files + `print(list[0].getAsFile()===null,list[2].getAsFile()===f);`
  );
  run(
    "DataTransferItem.getAsString",
    setup +
      `const value=await new Promise<string>(resolve=>list[1].getAsString(resolve));print(value);`,
    true
  );
  group("File", file, {
    lastModified: `print(f.lastModified);`,
    name: `print(f.name,f.size,f instanceof Blob,f.type,f.slice(1).size);`,
    webkitRelativePath: `print(f.webkitRelativePath==="");`
  });
  run(
    "FilePropertyBag.lastModified",
    file + `print(f.lastModified,new File([],"b",{lastModified:0}).lastModified);`
  );
  group("FileList", files, {
    item: `print(files.item(0)===f,files.item(1)===null);`,
    length: `print(files.length);list.add(new File([],"b"));print(files.length);`,
    "[Symbol.iterator]": `const it=files[Symbol.iterator]();print(it.next().value!.name,it.next().done);`
  });
  const channel = `const channel=new MessageChannel(),a=channel.port1,b=channel.port2;`;
  const close = `a.close();b.close();`;
  for (const [owner, object] of [
    ["MessagePort", "a"],
    ["MessageChannel", "channel"]
  ]) {
    run(owner, channel + `print(${object} instanceof ${owner});` + close);
    run(
      owner + ".prototype",
      channel + `print(${owner}.prototype.isPrototypeOf(${object}));` + close
    );
  }
  for (const port of ["port1", "port2"]) {
    run(
      "MessageChannel." + port,
      channel +
        `print(channel.${port}===${port === "port1" ? "a" : "b"},a!==b);` +
        close
    );
  }
  const delivery = `const data={value:7};const received=new Promise<number>(resolve=>{b.onmessage=e=>resolve(e.data.value);});
    a.postMessage(data);data.value=9;print(await received);`;
  run("MessagePort.postMessage", channel + delivery + close, true);
  const start = `const received=new Promise<string>(resolve=>b.addEventListener("message",e=>resolve(e.data)));
    a.postMessage("queued");b.start();print(await received);`;
  run("MessagePort.start", channel + start + close, true);
  for (const [owner, target, init, cleanup] of [
    ["MessagePort", "a", channel, close],
    ["MessageEventTarget", "a", channel, close],
    [
      "BroadcastChannel",
      "bc",
      `const bc=new BroadcastChannel("zx-local-test");`,
      "bc.close();"
    ]
  ]) {
    for (const type of ["message", "messageerror"]) {
      const listen =
        init +
        `let hits=0;const fn=(ev:MessageEvent)=>{print(ev.data,ev.target===${target});hits++};
        ${target}.addEventListener("${type}",fn);`;
      const dispatch = `${target}.dispatchEvent(new MessageEvent("${type}",{data:42}));print(hits);`;
      run(`${owner}EventMap.${type}`, listen + dispatch + cleanup);
      if (type === "message") {
        run(
          `${owner}.addEventListener`,
          listen + `${target}.addEventListener("message",fn);` + dispatch + cleanup
        );
        run(
          `${owner}.removeEventListener`,
          listen +
            dispatch +
            `${target}.removeEventListener("message",fn);` +
            dispatch +
            cleanup
        );
      }
      if (owner !== "MessagePort") {
        run(
          `${owner}.on${type}`,
          init +
            `let hits=0;${target}.on${type}=ev=>{hits++;print(ev.data);};` +
            dispatch +
            `${target}.on${type}=null;` +
            dispatch +
            cleanup
        );
      }
    }
  }
  const bc = `const bc=new BroadcastChannel("zx-local-test");`;
  run("BroadcastChannel", bc + `print(bc instanceof BroadcastChannel);bc.close();`);
  group("BroadcastChannel", bc, {
    name: `print(bc.name);bc.close();`,
    prototype: `print(Object.getPrototypeOf(bc)===BroadcastChannel.prototype);bc.close();`,
    close: `bc.close();try{bc.postMessage(1);print("sent")}catch(e){print((e as Error).name);}`
  });
  run(
    "BroadcastChannel.postMessage",
    bc +
      `const other=new BroadcastChannel(bc.name);
    const received=new Promise<string>(resolve=>{other.onmessage=e=>resolve(e.data);});
    bc.postMessage("payload");print(await received);other.close();bc.close();`,
    true
  );
  run(
    "MessagePort.close",
    channel +
      `let hits=0;b.onmessage=()=>hits++;a.close();a.postMessage(1);
    const barrier=new MessageChannel();const ready=new Promise<void>(resolve=>{barrier.port2.onmessage=()=>resolve();});
    barrier.port1.postMessage(2);await ready;print(hits);barrier.port1.close();barrier.port2.close();` +
      close,
    true
  );
}
