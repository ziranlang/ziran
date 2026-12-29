import type { browserProbes } from "./browser.ts";
// Force a style calculation on both sides of a real CSS opacity transition.
const css = `const el=document.createElement('div');el.style.cssText='opacity:1;transition:opacity 60s linear';document.body.appendChild(el);const before=window.getComputedStyle(el).opacity;el.style.opacity='0';const t=el.getAnimations()[0] as CSSTransition;`;
const start = `const t=document.startViewTransition({types:['forward','slide'],update(){document.body.textContent='updated';}});`;

export function documentTransitions({ run }: ReturnType<typeof browserProbes>) {
  const transition = (key: string, body: string) =>
    run("CSSTransition" + key, css + `try{${body}}finally{t.cancel();}`);
  transition(
    "",
    `print(before,t instanceof window.CSSTransition,t instanceof window.Animation,Object.prototype.toString.call(t));`
  );
  transition(
    ".prototype",
    `print(Object.getPrototypeOf(t)===window.CSSTransition.prototype,Object.getPrototypeOf(window.CSSTransition.prototype)===window.Animation.prototype);`
  );
  transition(
    ".transitionProperty",
    `print(t.transitionProperty,Reflect.set(t,'transitionProperty','color'),t.transitionProperty);`
  );
  for (const action of ["add", "remove"]) {
    transition(
      "." + action + "EventListener",
      `let n=0;const hit=()=>n++;t.addEventListener('finish',hit);t.${action}EventListener('finish',hit);t.dispatchEvent(new window.Event('finish'));print(n);t.removeEventListener('finish',hit);`
    );
  }
  const view = (name: string, body: string) =>
    run(
      name,
      start +
        `try{${body}}finally{t.skipTransition();await t.ready.catch(()=>{});await t.finished;}`,
      true
    );
  view(
    "Document.startViewTransition",
    `print(t instanceof window.ViewTransition);await t.updateCallbackDone;print(document.body.textContent);`
  );
  view(
    "Document.activeViewTransition",
    `print(document.activeViewTransition===t);t.skipTransition();await t.ready.catch(()=>{});await t.finished;print(document.activeViewTransition===null);`
  );
  view(
    "ViewTransition",
    `print(Object.prototype.toString.call(t),t instanceof window.ViewTransition);try{Reflect.construct(window.ViewTransition,[]);}catch(e){print((e as Error).name);}`
  );
  view(
    "ViewTransition.prototype",
    `print(Object.getPrototypeOf(t)===window.ViewTransition.prototype,t.constructor===window.ViewTransition);`
  );
  view(
    "ViewTransition.updateCallbackDone",
    `const p=t.updateCallbackDone;print(p===t.updateCallbackDone,await p,document.body.textContent);`
  );
  view(
    "ViewTransition.ready",
    `const p=t.ready;print(p===t.ready,await p,document.body.textContent);`
  );
  view(
    "ViewTransition.finished",
    `const done=t.finished;await t.ready;t.skipTransition();print(done===t.finished,await done,document.body.textContent);`
  );
  view(
    "ViewTransition.skipTransition",
    `t.skipTransition();try{await t.ready;}catch(e){print((e as Error).name);}await t.finished;print(document.body.textContent);`
  );
  view(
    "ViewTransition.types",
    `const set=t.types;print(set===t.types,set.size,set.has('slide'));set.delete('slide');print(t.types.has('slide'));`
  );
  view(
    "ViewTransitionTypeSet",
    `const set=t.types;set.add('forward');set.add('reverse');print(set instanceof window.ViewTransitionTypeSet,set.size,set.has('reverse'));set.clear();print(set.size);`
  );
  view(
    "ViewTransitionTypeSet.prototype",
    `print(Object.getPrototypeOf(t.types)===window.ViewTransitionTypeSet.prototype,t.types.constructor===window.ViewTransitionTypeSet);`
  );
  view(
    "ViewTransitionTypeSet.forEach",
    `const seen:string[]=[];t.types.forEach((value,key,set)=>{if(value===key&&set===t.types)seen.push(value);});print(seen.join());`
  );
  run(
    "StartViewTransitionOptions.types",
    `const options:StartViewTransitionOptions={types:['first','first','second']};const t=document.startViewTransition(options);options.types=[];print(t.types.size,t.types.has('second'));t.skipTransition();await t.ready.catch(()=>{});await t.finished;`,
    true
  );
  run(
    "StartViewTransitionOptions.update",
    `let n=0;const options:StartViewTransitionOptions={update:async()=>{await Promise.resolve();n++;}};const t=document.startViewTransition(options);print(n);await t.updateCallbackDone;print(n);t.skipTransition();await t.ready.catch(()=>{});await t.finished;`,
    true
  );
}
