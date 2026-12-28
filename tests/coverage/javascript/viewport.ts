import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Keep host dimensions, device names, history length and origins out of the
// reference output. Geometry observations use a fixed CSS box in the document.
export function viewport(p: Probes) {
  const { run, group } = browserProbes(p);
  run(
    "Navigator.maxTouchPoints",
    `const frame=document.createElement('iframe');document.body.appendChild(frame);const n=navigator.maxTouchPoints;print(Number.isInteger(n),n>=0,n===frame.contentWindow!.navigator.maxTouchPoints);`
  );
  const box = `const e=document.createElement('div');
    e.style.cssText='position:relative;width:80px;height:32px;padding:2px;border:3px solid;overflow:hidden';
    const child=document.createElement('div');child.style.cssText='height:64px;width:140px';
    e.appendChild(child);document.body.appendChild(e);`;
  run("Element", box + "print(e instanceof Element,child instanceof Element);");
  group("Element", box, {
    clientWidth: 'print(e.clientWidth);e.style.width="60px";print(e.clientWidth);',
    clientHeight: 'print(e.clientHeight);e.style.height="60px";print(e.clientHeight);',
    clientLeft:
      'print(e.clientLeft);e.style.borderLeftWidth="7px";print(e.clientLeft);',
    clientTop: 'print(e.clientTop);e.style.borderTopWidth="7px";print(e.clientTop);',
    scrollWidth: 'print(e.scrollWidth);child.style.width="40px";print(e.scrollWidth);',
    scrollHeight:
      'print(e.scrollHeight);child.style.height="10px";print(e.scrollHeight);',
    scrollTop: "e.scrollTop=7;print(e.scrollTop);e.scrollTop=-1;print(e.scrollTop);",
    scrollLeft:
      "e.scrollLeft=11;print(e.scrollLeft);e.scrollLeft=-1;print(e.scrollLeft);",
    scrollTo: "e.scrollTo(12,17);print(e.scrollLeft,e.scrollTop);",
    scroll: "e.scroll({top:5,left:3});print(e.scrollLeft,e.scrollTop);",
    scrollBy: "e.scrollTo(2,3);e.scrollBy(4,5);print(e.scrollLeft,e.scrollTop);",
    scrollIntoView: 'child.scrollIntoView({block:"end"});print(e.scrollTop>0);',
    checkVisibility:
      'print(e.checkVisibility());e.style.display="none";print(e.checkVisibility());',
    currentCSSZoom:
      'print(e.currentCSSZoom);e.style.zoom="2";print(child.currentCSSZoom);',
    hasPointerCapture: "print(e.hasPointerCapture(124));",
    setPointerCapture:
      "try{e.setPointerCapture(124)}catch(err){print((err as Error).name);}",
    releasePointerCapture:
      "try{e.releasePointerCapture(124)}catch(err){print((err as Error).name);}",
    getHTML:
      'child.textContent="one & two";print(e.getHTML().includes("one &amp; two"));',
    setHTMLUnsafe:
      'e.setHTMLUnsafe("<b>text</b>");print(e.firstElementChild!.tagName,e.textContent);',
    webkitMatchesSelector:
      'print(e.webkitMatchesSelector("div"),e.webkitMatchesSelector("span"));'
  });
  group("ScrollToOptions", box, {
    left: "e.scrollTo({left:7});print(e.scrollLeft,e.scrollTop);",
    top: "e.scrollTo({top:11});print(e.scrollLeft,e.scrollTop);"
  });
  group("ScrollIntoViewOptions", box, {
    block: 'child.scrollIntoView({block:"end"});print(e.scrollTop);',
    inline: 'child.scrollIntoView({inline:"end"});print(e.scrollLeft);'
  });
  group("HTMLElement", box, {
    offsetParent: "print(child.offsetParent===e);",
    offsetHeight: "print(e.offsetHeight);e.hidden=true;print(e.offsetHeight);",
    offsetWidth: "print(e.offsetWidth);e.hidden=true;print(e.offsetWidth);",
    offsetTop:
      'print(child.offsetTop);child.style.position="absolute";child.style.top="8px";print(child.offsetTop);',
    offsetLeft:
      'print(child.offsetLeft);child.style.position="absolute";child.style.left="6px";print(child.offsetLeft);',
    click: "let n=0;e.onclick=()=>n++;child.click();e.click();print(n);",
    dir: 'e.dir="rtl";print(e.getAttribute("dir"));e.setAttribute("dir","unknown");print(e.dir==="");',
    draggable:
      'e.draggable=true;print(e.getAttribute("draggable"));e.setAttribute("draggable","false");print(e.draggable);',
    hidden:
      'e.hidden=true;print(e.hasAttribute("hidden"));e.removeAttribute("hidden");print(e.hidden);',
    innerText: 'e.innerText="a\\nb";print(e.innerText,e.childNodes.length);',
    outerText: 'child.outerText="changed";print(e.textContent,child.parentNode);',
    spellcheck:
      'e.spellcheck=false;print(e.getAttribute("spellcheck"));e.setAttribute("spellcheck","true");print(e.spellcheck);',
    translate: 'e.translate=false;print(e.getAttribute("translate"),child.translate);',
    autocapitalize:
      'e.autocapitalize="words";print(e.getAttribute("autocapitalize"),e.autocapitalize);',
    autocorrect:
      'e.autocorrect=false;print(e.getAttribute("autocorrect"),e.autocorrect);',
    writingSuggestions:
      'e.writingSuggestions="false";print(e.getAttribute("writingsuggestions"),e.writingSuggestions);',
    popover:
      'e.popover="manual";print(e.getAttribute("popover"));e.removeAttribute("popover");print(e.popover);',
    showPopover: 'e.popover="auto";e.showPopover();print(e.matches(":popover-open"));',
    hidePopover:
      'e.popover="auto";e.showPopover();e.hidePopover();print(e.matches(":popover-open"));',
    togglePopover: 'e.popover="manual";print(e.togglePopover(),e.togglePopover());'
  });
  group(
    "HTMLOrSVGElement",
    'const el=document.createElement("button");document.body.appendChild(el);const button:HTMLOrSVGElement=el;',
    {
      autofocus: 'button.autofocus=true;print(el.hasAttribute("autofocus"));',
      blur: "button.focus();button.blur();print(document.activeElement===el);",
      focus: "button.focus();print(document.activeElement===el);",
      dataset: 'button.dataset.itemId="42";print(el.getAttribute("data-item-id"));',
      nonce: 'button.nonce="test";print(el.getAttribute("nonce"));',
      tabIndex: 'button.tabIndex=3;print(el.getAttribute("tabindex"));'
    }
  );
  run(
    "ElementCSSInlineStyle.style",
    box +
      "const styled:ElementCSSInlineStyle=e;print(styled.style.width,styled.style.height);"
  );
  run("Window", "print(window instanceof Window,window===globalThis);");
  group("Window", "const w=window;", {
    prototype: "print(Window.prototype.isPrototypeOf(w));",
    closed: "print(w.closed);",
    document: "print(w.document===document,w.document.defaultView===w);",
    event:
      'const ev=new Event("probe");w.addEventListener("probe",()=>print(w.event===ev));w.dispatchEvent(ev);print(w.event===undefined);',
    frames: "print(w.frames===w,w.frames.length);",
    length:
      'print(w.length);const f=document.createElement("iframe");document.body.appendChild(f);print(w.length);f.remove();print(w.length);',
    getComputedStyle:
      box + "print(w.getComputedStyle(e).width,w.getComputedStyle(e).height);",
    innerHeight: "print(w.innerHeight>0,w.innerHeight===Math.trunc(w.innerHeight));",
    innerWidth: "print(w.innerWidth>0,w.innerWidth===Math.trunc(w.innerWidth));",
    name: 'w.name="probe";print(w.name);w.name="";',
    status: 'w.status="ready";print(w.status);',
    matchMedia: 'print(w.matchMedia("all").matches,w.matchMedia("not all").matches);',
    self: "print(w.self===w);",
    window: "print(w.window===w);",
    opener: "print(w.opener===null);",
    history: "print(w.history===w.history,w.history.length>0);",
    location: "print(w.location===document.location,w.location.href===document.URL);",
    navigator: "print(w.navigator===w.navigator,typeof w.navigator.language);",
    clientInformation: "print(w.clientInformation===w.navigator);",
    customElements:
      'print(w.customElements===w.customElements,w.customElements.get("unregistered-element"));',
    devicePixelRatio:
      "print(Number.isFinite(w.devicePixelRatio),w.devicePixelRatio>0);",
    screen: "print(w.screen===w.screen,w.screen.width>0,w.screen.height>0);",
    visualViewport:
      "print(w.visualViewport===w.visualViewport,w.visualViewport!.scale>0);",
    pageXOffset: "print(w.pageXOffset,w.pageXOffset===w.scrollX);",
    pageYOffset: "print(w.pageYOffset,w.pageYOffset===w.scrollY);",
    scrollX: "print(w.scrollX);",
    scrollY: "print(w.scrollY);"
  });
  for (const bar of [
    "locationbar",
    "menubar",
    "personalbar",
    "scrollbars",
    "statusbar",
    "toolbar"
  ]) {
    run(
      `Window.${bar}`,
      `print(window.${bar}===window.${bar},typeof window.${bar}.visible);`
    );
  }
  run("BarProp", "print(window.toolbar instanceof BarProp);");
  run(
    "BarProp.prototype",
    "print(Object.getPrototypeOf(window.toolbar)===BarProp.prototype);"
  );
  run(
    "BarProp.visible",
    "print(typeof window.toolbar.visible,window.toolbar.visible===window.menubar.visible);"
  );
  const view = "const v=window.visualViewport!;";
  run("VisualViewport", view + "print(v instanceof VisualViewport);");
  group("VisualViewport", view, {
    prototype: "print(Object.getPrototypeOf(v)===VisualViewport.prototype);",
    width: "print(v.width>0,Math.round(v.width)===window.innerWidth);",
    height: "print(v.height>0,Math.round(v.height)===window.innerHeight);",
    scale: "print(v.scale);",
    offsetLeft: "print(v.offsetLeft);",
    offsetTop: "print(v.offsetTop);",
    pageLeft: "print(v.pageLeft);",
    pageTop: "print(v.pageTop);"
  });
  const screen = "const display=window.screen;";
  run("Screen", screen + "print(display instanceof Screen);");
  group("Screen", screen, {
    prototype: "print(Object.getPrototypeOf(display)===Screen.prototype);",
    width: "print(display.width>0);",
    height: "print(display.height>0);",
    availWidth: "print(display.availWidth>0,display.availWidth<=display.width);",
    availHeight: "print(display.availHeight>0,display.availHeight<=display.height);",
    colorDepth: "print(display.colorDepth>0);",
    pixelDepth: "print(display.pixelDepth>0,display.pixelDepth===display.colorDepth);",
    orientation:
      "print(display.orientation===display.orientation,display.orientation.type.length>0);"
  });
  const orientation = screen + "const o=display.orientation;";
  run("ScreenOrientation", orientation + "print(o instanceof ScreenOrientation);");
  group("ScreenOrientation", orientation, {
    prototype: "print(Object.getPrototypeOf(o)===ScreenOrientation.prototype);",
    angle: "print(o.angle%90===0);",
    type: "print(/^(landscape|portrait)-(primary|secondary)$/.test(o.type));"
  });
  for (const [name, setup, target, event] of [
    ["ScreenOrientation", orientation, "o", "change"],
    ["VisualViewport", view, "v", "resize"],
    ["VisualViewport", view, "v", "scroll"]
  ]) {
    const send = `${target}.dispatchEvent(new Event("${event}"));print(n);`;
    const init = setup + "let n=0;const fn=()=>n++;";
    run(
      `${name}.on${event}`,
      init + `${target}.on${event}=fn;` + send + `${target}.on${event}=null;` + send
    );
    const listen = init + `${target}.addEventListener("${event}",fn);`;
    run(
      `${name}EventMap.${event}`,
      setup +
        `${target}.addEventListener("${event}",ev=>print(ev.type,ev.target===${target}));${target}.dispatchEvent(new Event("${event}"));`
    );
    if (event !== "scroll") {
      run(`${name}.addEventListener`, listen + send);
      run(
        `${name}.removeEventListener`,
        listen + send + `${target}.removeEventListener("${event}",fn);` + send
      );
    }
  }
}

export function navigatorProbes(p: Probes) {
  const { run } = browserProbes(p);
  const setup = `const n=window.navigator;const frame=document.createElement('iframe');document.body.appendChild(frame);const other=frame.contentWindow!.navigator;`;
  run(
    "Navigator",
    setup +
      `print(n===window.navigator,n!==other,n instanceof window.Navigator,other instanceof window.Navigator);try{Reflect.construct(window.Navigator,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "Navigator.prototype",
    setup +
      `const proto=window.Navigator.prototype;print(Object.getPrototypeOf(n)===proto,Object.getPrototypeOf(other)!==proto,proto.constructor===window.Navigator);const getter=Object.getOwnPropertyDescriptor(proto,'language')!.get!;print(getter.call(n)===n.language);try{getter.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "NavigatorLanguage.language",
    setup +
      `print(typeof n.language,n.language.length>0,n.language===n.languages[0],n.language===other.language);`
  );
  run(
    "NavigatorLanguage.languages",
    setup +
      `const langs=n.languages;print(langs===n.languages,langs!==other.languages,Array.isArray(langs),langs.length>0,Object.isFrozen(langs));try{(langs as string[]).push('xx');}catch(e){print((e as Error).name);}print(langs[0]===n.language);`
  );
  run(
    "NavigatorConcurrentHardware.hardwareConcurrency",
    setup +
      `const cpus=n.hardwareConcurrency;print(Number.isSafeInteger(cpus),cpus>0,cpus===other.hardwareConcurrency);`
  );
  run(
    "NavigatorOnLine.onLine",
    setup +
      `const status=n.onLine;print(typeof status,status===other.onLine,status===n.onLine);`
  );
  run(
    "NavigatorAutomationInformation.webdriver",
    setup +
      `const automated=n.webdriver;print(typeof automated,automated===other.webdriver,Reflect.set(n,'webdriver',!automated),n.webdriver===automated);`
  );
  run(
    "NavigatorCookies.cookieEnabled",
    setup +
      `const enabled=n.cookieEnabled;print(typeof enabled,enabled===other.cookieEnabled,Reflect.set(n,'cookieEnabled',!enabled),n.cookieEnabled===enabled);`
  );
  run(
    "NavigatorPlugins.javaEnabled",
    setup +
      `print(n.javaEnabled(),other.javaEnabled());try{n.javaEnabled.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "NavigatorPlugins.pdfViewerEnabled",
    setup +
      `const enabled=n.pdfViewerEnabled;print(typeof enabled,enabled===other.pdfViewerEnabled,enabled===Boolean(n.mimeTypes.namedItem('application/pdf')));`
  );
  run(
    "NavigatorPlugins.mimeTypes",
    setup +
      `const types=n.mimeTypes;print(types===n.mimeTypes,types!==other.mimeTypes,types.item(types.length),types.namedItem('application/x-missing'));`
  );
  run(
    "NavigatorPlugins.plugins",
    setup +
      `const list=n.plugins;print(list===n.plugins,list!==other.plugins,list.item(list.length),list.namedItem('missing plug-in'));`
  );
  run(
    "Navigator.userActivation",
    setup +
      `const a=n.userActivation;print(a===n.userActivation,a!==other.userActivation,typeof a.isActive,typeof a.hasBeenActive);`
  );
  run(
    "UserActivation",
    setup +
      `const a=n.userActivation;print(a instanceof window.UserActivation,other.userActivation instanceof window.UserActivation);try{Reflect.construct(window.UserActivation,[]);}catch(e){print((e as Error).name);}`
  );
  run(
    "UserActivation.prototype",
    setup +
      `const proto=window.UserActivation.prototype;print(Object.getPrototypeOf(n.userActivation)===proto,proto.constructor===window.UserActivation);const read=Object.getOwnPropertyDescriptor(proto,'isActive')!.get!;print(read.call(n.userActivation)===n.userActivation.isActive);try{read.call({});}catch(e){print((e as Error).name);}`
  );
  for (const key of ["isActive", "hasBeenActive"]) {
    run(
      "UserActivation." + key,
      setup +
        `const a=n.userActivation;const before=a.${key};const button=document.createElement('button');document.body.appendChild(button);button.click();print(typeof before,a.${key}===before,Reflect.set(a,'${key}',!before),a.${key}===before);`
    );
  }
  // The host identifies itself. Do not require the browser's platform or vendor.
  for (const [key, observation] of [
    ["appCodeName", "print(v);"],
    ["appName", "print(v);"],
    ["product", "print(v);"],
    ["vendorSub", "print(v);"],
    ["platform", "print(v.length>0);"],
    ["userAgent", "print(v.length>0);"],
    ["vendor", `print(['','Google Inc.','Apple Computer, Inc.'].includes(v));`],
    ["productSub", `print(v==='20030107'||v==='20100101');`],
    [
      "appVersion",
      `print(n.userAgent.startsWith('Mozilla/5.0 (')?v.startsWith('5.0 ('):v==='');`
    ]
  ]) {
    run(
      "NavigatorID." + key,
      setup +
        `const v=n.${key};print(typeof v,v===other.${key},Reflect.set(n,'${key}','changed'),v===n.${key});` +
        observation
    );
  }
  for (const [name, prop] of [
    ["MimeTypeArray", "mimeTypes"],
    ["PluginArray", "plugins"]
  ]) {
    const base = setup + `const list=n.${prop};const C=window.${name};`;
    run(
      name,
      base +
        `print(list instanceof C,other.${prop} instanceof C);try{Reflect.construct(C,[]);}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".prototype",
      base +
        `print(Object.getPrototypeOf(list)===C.prototype,C.prototype.constructor===C);try{C.prototype.item.call({},0);}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".length",
      base +
        `const count=list.length;print(Number.isInteger(count),count>=0,count===other.${prop}.length,Reflect.set(list,'length',count+1),list.length===count);`
    );
    run(
      name + ".item",
      base +
        `print(list.item(list.length),list.item(-1),list.item(0)===(list[0]??null));try{Reflect.apply(list.item,list,[]);}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".namedItem",
      base +
        `const missing={toString(){print('converted');return 'missing-entry';}};print(Reflect.apply(list.namedItem,list,[missing]));try{Reflect.apply(list.namedItem,list,[]);}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".[Symbol.iterator]",
      base +
        `const it=list[Symbol.iterator]();let same=true;for(let i=0;i<list.length;i++)same=same&&it.next().value===list.item(i);print(same,it.next().done,it.next().done);`
    );
  }
  run(
    "PluginArray.refresh",
    setup +
      `const list=n.plugins;const before=list.length;print(list.refresh(),n.plugins===list,list.length===before);try{list.refresh.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "Navigator.doNotTrack",
    setup +
      `const dnt=n.doNotTrack;print(dnt===null||dnt==='1'||dnt==='0',dnt===other.doNotTrack,Reflect.set(n,'doNotTrack','override'),n.doNotTrack===dnt);const read=Object.getOwnPropertyDescriptor(window.Navigator.prototype,'doNotTrack')!.get!;print(read.call(other)===dnt);try{read.call({});}catch(e){print((e as Error).name);}`
  );
}
