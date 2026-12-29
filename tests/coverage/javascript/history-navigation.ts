import type { browserProbes } from "./browser.ts";

const child = `const frame=document.createElement('iframe');document.body.appendChild(frame);const w=frame.contentWindow!;`;
const inactive = child + `const h=w.history;const n=w.navigation;frame.remove();`;
// Initial about:blank frames have no exposed navigation entries. Create one
// explicitly so this condition does not depend on the runner's outer page.
const blank = child + `const n=w.navigation;`;
const nav = `const n=window.navigation;`;
const invalid = `'https://git.waozi.xyz:bad'`;
const settle = `const reason=(e:Error)=>e.name;const [c,f]=await Promise.all([r.committed!.catch(reason),r.finished!.catch(reason)]);`;

export function historyNavigation({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "History",
    `const h=window.history;print(h instanceof window.History,h===window.history,h.length>0);`
  );
  run(
    "History.prototype",
    `print(Object.getPrototypeOf(window.history)===window.History.prototype,window.history.constructor===window.History);`
  );
  for (const op of ["back()", "forward()", "go(-1)"]) {
    run(
      "History." + op.split("(")[0],
      inactive + `try{print(h.${op});}catch(e){print((e as Error).name);}`
    );
  }
  run(
    "Navigation",
    nav +
      `print(n instanceof window.Navigation,n===window.navigation,Object.prototype.toString.call(n));`
  );
  group("Navigation", nav, {
    prototype: `print(Object.getPrototypeOf(n)===window.Navigation.prototype,n.constructor===window.Navigation);`,
    transition: `print(n.transition,Reflect.set(n,'transition',null),n.transition);`
  });
  group("Navigation", blank, {
    entries: `const entries=n.entries();print(Array.isArray(entries),entries.length,entries!==n.entries());`,
    currentEntry: `print(n.currentEntry,Reflect.set(n,'currentEntry',null),n.currentEntry);`,
    activation: `print(n.activation,Reflect.set(n,'activation',null),n.activation);`,
    updateCurrentEntry: `try{n.updateCurrentEntry({state:{value:3}});}catch(e){print((e as Error).name);}`
  });
  for (const [op, args] of [
    ["back", ""],
    ["forward", ""],
    ["traverseTo", "'missing'"]
  ]) {
    run(
      "Navigation." + op,
      nav + `const r=n.${op}(${args});` + settle + `print(c,f);`,
      true
    );
  }
  run(
    "Navigation.reload",
    inactive + `const r=n.reload();` + settle + `print(c,f);`,
    true
  );
  run(
    "Navigation.navigate",
    nav + `const r=n.navigate(${invalid});` + settle + `print(c,f);`,
    true
  );
  for (const key of ["committed", "finished"]) {
    run(
      "NavigationResult." + key,
      nav +
        `const r=n.navigate(${invalid});` +
        settle +
        `print(r.${key} instanceof Promise,r.finished!==r.committed,${key === "committed" ? "c" : "f"});`,
      true
    );
  }
  for (const [key, value] of [
    ["history", "'replace' as const"],
    ["state", "{value:7}"],
    ["info", "'probe'"]
  ]) {
    run(
      key === "info" ? "NavigationOptions.info" : "NavigationNavigateOptions." + key,
      nav +
        `let read=false;const r=n.navigate(${invalid},{get ${key}(){read=true;return ${value};}});` +
        settle +
        `print(read,c,f);`,
      true
    );
  }
  run(
    "NavigationReloadOptions.state",
    inactive +
      `let read=false;const r=n.reload({get state(){read=true;return 4;}});` +
      settle +
      `print(read,c,f);`,
    true
  );
  run(
    "NavigationUpdateCurrentEntryOptions.state",
    blank +
      `let read=false;try{n.updateCurrentEntry({get state(){read=true;return 4;}});}catch(e){print(read,(e as Error).name);}`
  );
}
