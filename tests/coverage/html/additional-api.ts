import { verify } from "./api.ts";
// The inventory's receiver spelling is retained. Its anchor identifies the 2D context getter.
verify(
  ["OffscreenCanvas.canvas"],
  `const a=new OffscreenCanvas(7,3);const c=a.getContext('2d');c.canvas.width=11;print(c.canvas===a && a.width===11 && c.canvas.height===3);`
);
verify(
  ["platform object.[[Detached]]"],
  `const a=new OffscreenCanvas(3,4);a.getContext('2d').fillRect(0,0,1,1);const b=a.transferToImageBitmap();const renderer=document.createElement('canvas').getContext('bitmaprenderer');renderer.transferFromImageBitmap(b);let blocked=false;try{renderer.transferFromImageBitmap(b);}catch(e){if(e && typeof e==='object' && 'name' in e)blocked=e.name==='InvalidStateError';}print(blocked && b.width===0 && b.height===0);`
);
verify(
  [
    "interface/PageRevealEvent",
    "dictionary/PageRevealEventInit",
    "dict-member/PageRevealEventInit.viewTransition",
    "PageRevealEvent.viewTransition",
    "dict-member/PageSwapEventInit.viewTransition",
    "PageSwapEvent.viewTransition"
  ],
  `const t=document.startViewTransition(()=>{});const a=new PageRevealEvent('pagereveal',{viewTransition:t});const b=new PageSwapEvent('pageswap',{viewTransition:t});print(a.viewTransition===t && b.viewTransition===t && new PageRevealEvent('pagereveal').viewTransition===null);`
);
verify(
  [
    "Navigation.reload(options)",
    "dictionary/NavigationReloadOptions",
    "dict-member/NavigationReloadOptions.state",
    "enum-value/NavigationType.reload"
  ],
  `const old=navigation.currentEntry;let seen=false;navigation.onnavigate=e=>{seen=e.navigationType==='reload' && e.destination.getState().marker===2;e.intercept();};navigation.reload({state:{marker:2}}).finished.then(entry=>print(seen && entry===old && entry.getState().marker===2));`
);
verify(
  ["HTMLInputElement.alpha", "HTMLInputElement.colorSpace"],
  `const a=document.createElement('input');a.type='color';a.alpha=true;a.colorSpace='DISPLAY-P3';const set=a.hasAttribute('alpha') && a.colorSpace==='display-p3';a.removeAttribute('alpha');a.colorSpace='invalid';print(set && !a.alpha && a.colorSpace==='limited-srgb');`
);
verify(
  ["HTMLInputElement.width", "HTMLInputElement.height"],
  `const a=document.createElement('input');a.type='image';a.width=11;a.height=7;const size=a.width===11 && a.height===7 && a.getAttribute('width')==='11';a.type='text';print(size && a.width===0 && a.height===0);`
);
verify(
  ["HTMLMediaElement.loading"],
  `const v=document.createElement('video');v.loading='LAZY';const lazy=v.loading;v.loading='other';print(lazy==='lazy' && v.loading==='eager');`
);
// WHATWG DOM, HTMLElement IDL specifies [ReflectRange=(0, 8)] and a boolean reset.
verify(
  ["HTMLElement.headingOffset", "HTMLElement.headingReset"],
  `const el=document.createElement('section');el.headingOffset=9;el.headingReset=true;const set=el.headingOffset===8 && el.hasAttribute('headingreset');el.removeAttribute('headingreset');el.removeAttribute('headingoffset');print(set && !el.headingReset && el.headingOffset===0);`
);
verify(
  ["HTMLTemplateElement.shadowRootSlotAssignment"],
  `const a=document.createElement('template');a.shadowRootSlotAssignment='MANUAL';const set=a.shadowRootSlotAssignment==='manual';a.shadowRootSlotAssignment='unknown';print(set && a.shadowRootSlotAssignment==='named');`
);
verify(
  ["HTMLTemplateElement.shadowRootCustomElementRegistry"],
  `const a=document.createElement('template');a.shadowRootCustomElementRegistry='scope';const set=a.getAttribute('shadowrootcustomelementregistry')==='scope';a.removeAttribute('shadowrootcustomelementregistry');print(set && a.shadowRootCustomElementRegistry==='');`
);
verify(
  ["HTMLTemplateElement.htmlFor"],
  `const a=document.createElement('template');a.htmlFor='item';const raw=a.getAttribute('for');a.setAttribute('for','other');print(raw==='item' && a.htmlFor==='other');`
);
// WHATWG embedded content, HTMLImageElement IDL specifies [Reflect] boolean controls.
verify(
  ["HTMLImageElement.controls"],
  `const a=document.createElement('img');a.controls=true;const set=a.hasAttribute('controls');a.removeAttribute('controls');print(set && !a.controls);`
);
verify(
  ["HTMLStyleElement.disabled"],
  `const style=document.createElement('style');style.textContent='div { color: red; }';document.head.append(style);style.disabled=true;const disabled=style.sheet.disabled;style.sheet.disabled=false;print(disabled && !style.disabled);`
);
verify(
  ["HTMLLinkElement.disabled"],
  `const a=document.createElement('link');a.disabled=true;const set=a.hasAttribute('disabled');a.removeAttribute('disabled');print(set && !a.disabled);`
);

verify(
  ["HTMLImageElement.decode()"],
  `const img=document.createElement('img');img.decode().catch(e=>print(e.name==='EncodingError' && img.naturalWidth===0));`
);
verify(
  ["Location.reload()"],
  `const old=navigation.currentEntry;let reload=false;navigation.onnavigate=e=>{reload=e.navigationType==='reload' && !e.hashChange;e.intercept();};navigation.onnavigatesuccess=()=>print(reload && navigation.currentEntry===old);location.reload();`
);
