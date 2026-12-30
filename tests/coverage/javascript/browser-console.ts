import { MARK } from "../typescript/probes.ts";
import type { browserProbes } from "./browser.ts";
// Observe the page API's argument conversion and invocation behavior. The separate
// Node console suite owns comparisons of rendered stdout and stderr.
export function browserConsole({ marked }: ReturnType<typeof browserProbes>) {
  const setup = `const c=window.console;let reads=0;const label={toString(){reads++;return 'probe';}};`;
  for (const [name, body] of Object.entries({
    assert: `c.assert(true,'%s',label);print(reads);print(c.assert(false,'%s',label),reads);`,
    clear: `c.group('one');c.group('two');print(c.clear(),c.groupEnd());`,
    count: `print(Reflect.apply(c.count,c,[label]),Reflect.apply(c.count,c,[label]),reads);c.countReset('probe');`,
    countReset: `c.count('probe');print(Reflect.apply(c.countReset,c,[label]),reads);`,
    dir: `const obj={get value(){reads++;return 3;}};print(c.dir(obj),reads,Object.keys(obj).join(','));`,
    dirxml: `const el=document.createElement('span');el.textContent='probe';print(c.dirxml(el),el.outerHTML);`,
    group: `print(c.group('%s',label),reads);c.groupEnd();`,
    groupCollapsed: `print(c.groupCollapsed('%s',label),reads);c.groupEnd();`,
    groupEnd: `c.group('outer');c.groupCollapsed('inner');const end=c.groupEnd;print(end(),end(),end());`,
    table: `const rows=[{get a(){reads++;return 7;},b:3}];print(c.table(rows,['a']),reads,rows.length);`,
    time: `print(Reflect.apply(c.time,c,[label]),reads);c.timeEnd('probe');`,
    timeEnd: `c.time('probe');print(Reflect.apply(c.timeEnd,c,[label]),reads);`,
    timeLog: `c.time('probe');print(Reflect.apply(c.timeLog,c,[label,'checkpoint']),reads);c.timeEnd('probe');`,
    timeStamp: `print(Reflect.apply(c.timeStamp,c,[label]),reads);`,
    trace: `const trace=c.trace;print(trace('%s',label),reads);`
  })) {
    marked(
      "console." + name,
      (
        setup +
        body +
        `const method=c.${name};print(method.name,method.length,method===window.console.${name});try{Reflect.construct(method,[]);}catch(e){print((e as Error).name);}`
      ).replaceAll("print(", `print("${MARK}",`)
    );
  }
}
