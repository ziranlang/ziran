import { verify } from "./api.ts";

verify(
  [
    "interface/Storage",
    "interface/WindowLocalStorage",
    "interface/WindowSessionStorage",
    "WindowLocalStorage.localStorage",
    "WindowSessionStorage.sessionStorage",
    "Storage.length",
    "Storage.key(index)",
    "Storage.setItem(key, value)",
    "Storage.getItem(key)",
    "Storage.removeItem(key)",
    "Storage.clear()"
  ],
  `const local=window.localStorage;const session=window.sessionStorage;
 local.setItem("sample","local");session.setItem("sample","session");const distinct=local.length===1 && local.key(0)==="sample" && local.getItem("sample")==="local" && session.getItem("sample")==="session";local.removeItem("sample");session.clear();print(distinct && local.getItem("sample")===null && session.length===0);`
);
verify(
  [
    "StorageEvent.storageArea",
    "StorageEvent.initStorageEvent(type, bubbles, cancelable, key, oldValue, newValue, url, storageArea)"
  ],
  `const e=new StorageEvent("old");e.initStorageEvent("storage",true,false,"k","old","new","https://waozi.xyz/",window.sessionStorage);print(e.type==="storage" && e.bubbles && e.key==="k" && e.newValue==="new" && e.storageArea===window.sessionStorage);`
);
verify(
  [
    "MessageEvent.initMessageEvent(type, bubbles, cancelable, data, origin, lastEventId, source, ports)",
    "interface/MessageChannel",
    "MessageChannel.port1",
    "MessageChannel.port2"
  ],
  `const channel=new MessageChannel();const e=new MessageEvent("old");e.initMessageEvent("message",false,true,"data","https://waozi.xyz","id",channel.port1,[channel.port2]);print(e.type==="message" && e.data==="data" && e.source===channel.port1 && e.ports[0]===channel.port2 && e.source!==e.ports[0]);`
);
const transfer = "const d=new DataTransfer();";
verify(
  [
    "interface/DataTransfer",
    "constructor/DataTransfer.DataTransfer()",
    "DataTransfer.types",
    "DataTransfer.setData(format, data)",
    "DataTransfer.getData(format)",
    "DataTransfer.clearData(format)"
  ],
  transfer +
    `d.setData("TEXT/PLAIN","a");d.setData("text/html","<i>");d.setData("text/plain","b");const ordered=d.types.join(",")==="text/html,text/plain" && d.getData("text/plain")==="b";d.clearData("text/html");print(ordered && d.getData("text/html")==="" && d.types.length===1);`
);
verify(
  [
    "interface/DataTransferItemList",
    "interface/DataTransferItem",
    "DataTransfer.items",
    "DataTransferItem.kind",
    "DataTransferItem.type",
    "DataTransferItemList.length",
    "DataTransferItemList.add()",
    "DataTransferItemList.remove(index)",
    "DataTransferItemList.clear()"
  ],
  transfer +
    `const items=d.items;items.add("a","text/plain");items.add("b","text/html");items.remove(0);const kept=items.length===1 && items[0].kind==="string" && items[0].type==="text/html";items.clear();print(kept && d.items.length===0);`
);
verify(
  ["DataTransfer.files", "DataTransferItem.getAsFile()"],
  transfer +
    `const file=new File(["abc"],"x.txt");d.items.add(file);print(d.files.length===1 && d.files[0]===file && d.items[0].getAsFile()===file);`
);
verify(
  ["DataTransfer.dropEffect", "DataTransfer.effectAllowed"],
  transfer +
    `d.dropEffect="move";d.effectAllowed="copy";print(d.dropEffect==="none" && d.effectAllowed==="none");`
);
const mounted = 'const el=document.createElement("div");document.body.append(el);';
verify(
  [
    "interface/ElementContentEditable",
    "ElementContentEditable.contentEditable",
    "ElementContentEditable.isContentEditable"
  ],
  mounted +
    `const child=document.createElement("span");el.append(child);el.contentEditable="true";const inherited=child.isContentEditable;el.contentEditable="inherit";print(inherited && !el.hasAttribute("contenteditable") && !child.isContentEditable);`
);
for (const [key, value] of [
  ["inputMode", "decimal"],
  ["enterKeyHint", "search"]
]) {
  verify(
    [`ElementContentEditable.${key}`],
    mounted +
      `el.${key}="${value}";const set=el.getAttribute("${key}")==="${value}";el.setAttribute("${key}","invalid");print(set && el.${key}==="");`
  );
}
verify(
  ["HTMLElement.innerText", "HTMLElement.outerText"],
  mounted +
    `el.innerText="one\\ntwo";const lines=el.innerHTML==="one<br>two";el.outerText="after";print(lines && document.body.lastChild.textContent==="after" && el.parentNode===null);`
);
verify(
  ["HTMLElement.hidden"],
  mounted +
    `el.hidden="until-found";const hidden=el.hidden==="until-found" && el.hasAttribute("hidden");el.hidden=false;print(hidden && !el.hasAttribute("hidden"));`
);
for (const [key, attr, on, off] of [
  ["draggable", "draggable", "true", "false"],
  ["spellcheck", "spellcheck", "true", "false"],
  ["translate", "translate", "yes", "no"],
  ["autocorrect", "autocorrect", "on", "off"]
]) {
  verify(
    [`HTMLElement.${key}`],
    mounted +
      `el.${key}=true;const on=el.getAttribute("${attr}")==="${on}";el.setAttribute("${attr}","${off}");print(on && el.${key}===false);`
  );
}
verify(
  ["HTMLElement.autocapitalize", "HTMLElement.writingSuggestions"],
  mounted +
    `el.setAttribute("autocapitalize","on");el.setAttribute("writingsuggestions","false");print(el.autocapitalize==="sentences" && el.writingSuggestions==="false");`
);
verify(
  [
    "interface/HTMLOrSVGOrMathMLElement",
    "HTMLOrSVGOrMathMLElement.dataset",
    "HTMLOrSVGOrMathMLElement.autofocus",
    "HTMLOrSVGOrMathMLElement.tabIndex"
  ],
  mounted +
    `el.dataset.itemName="row";el.autofocus=true;el.tabIndex=3;print(el.getAttribute("data-item-name")==="row" && el.hasAttribute("autofocus") && el.getAttribute("tabindex")==="3");`
);
verify(
  ["HTMLOrSVGOrMathMLElement.nonce", "HTMLOrSVGOrMathMLElement.[[CryptographicNonce]]"],
  `const s=document.createElement("script");s.nonce="abc";const privateValue=s.nonce==="abc" && !s.hasAttribute("nonce");s.setAttribute("nonce","first");const updated=s.nonce==="first";s.nonce="next";const copy=s.cloneNode(false);s.removeAttribute("nonce");print(privateValue && updated && copy.nonce==="next" && copy.getAttribute("nonce")==="first" && s.nonce==="");`
);
verify(
  [
    "DocumentOrShadowRoot.activeElement",
    "HTMLOrSVGOrMathMLElement.focus(options)",
    "HTMLOrSVGOrMathMLElement.blur()",
    "event/Window,HTMLElement.focus",
    "event/Window,HTMLElement.blur",
    "dictionary/FocusOptions",
    "dict-member/FocusOptions.preventScroll"
  ],
  mounted +
    `const box=document.createElement("div");box.style.cssText="height:30px;overflow:auto";document.body.append(box);box.innerHTML="<div style='height:200px'></div>";box.append(el);el.style.height="20px";el.tabIndex=0;let events="";el.onfocus=()=>{events+="f";};el.onblur=()=>{events+="b";};el.focus({preventScroll:true});const focused=document.activeElement===el && box.scrollTop===0;el.blur();const blurred=document.activeElement!==el && events==="fb";el.focus({preventScroll:false});print(focused && blurred && box.scrollTop>0);`
);
verify(
  [
    "HTMLDialogElement.show()",
    "HTMLDialogElement.close(returnValue)",
    "HTMLDialogElement.returnValue",
    "HTMLDialogElement.showModal()",
    "HTMLDialogElement.requestClose(returnValue)",
    "event/CloseWatcher,HTMLElement.cancel"
  ],
  `const d=document.createElement("dialog");document.body.append(d);d.show();const opened=d.open;d.close("first");const closed=!d.open && d.returnValue==="first";d.showModal();let canceled=false;d.oncancel=e=>{e.preventDefault();canceled=true;};d.requestClose("second");print(opened && closed && canceled && d.open && d.returnValue==="first");`
);
