import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function domLists(p: Probes) {
  const { run, group } = browserProbes(p);
  // querySelectorAll returns a static list. Mutations after the query must
  // neither reorder its elements nor replace detached members during iteration.
  const query = `const root=document.createElement('div');root.innerHTML='<i id="a"></i><i id="b"></i>';const list:NodeListOf<HTMLElement>=root.querySelectorAll('i');const first=list[0];first.remove();root.appendChild(document.createElement('i'));`;
  group("NodeListOf", query, {
    item: `print(list.item(0)===first,list.item(1).id,list.item(2)===null);`,
    forEach: `const seen:string[]=[];const ctx={};list.forEach(function(this:object,e,i,all){seen.push([this===ctx,e.id,i,all===list].join());},ctx);print(seen.join('|'));`,
    entries: `const it=list.entries();const a=it.next().value!,b=it.next().value!;print(a[0],a[1]===first,b[0],b[1].id,it.next().done);`,
    keys: `const it=list.keys();print(it.next().value,it.next().value,it.next().done);`,
    values: `const it=list.values();print(it.next().value===first,it.next().value!.id,it.next().done);`,
    "[Symbol.iterator]": `const it=list[Symbol.iterator]();print(it.next().value!.id,it.next().value===list[1],it.next().done);`
  });
  const form = `const form=document.createElement('form');form.innerHTML='<input type="radio" name="pick" checked><input type="radio" name="pick" value="two">';const list=form.elements.namedItem('pick') as RadioNodeList;`;
  run(
    "RadioNodeList.value",
    form +
      `print(list.value);list.value='two';print(list.value,(list[0] as HTMLInputElement).checked,(list[1] as HTMLInputElement).checked);list.value='missing';print(list.value);list.value='on';print(list.value);`
  );
  const all = `const all=document.all;const n=all.length;const a=document.createElement('div');a.id='entry-a';document.body.appendChild(a);`;
  run(
    "Document.all",
    all +
      `print(all===document.all,all.namedItem('entry-a')===a);a.remove();print(all.namedItem('entry-a')===null);`
  );
  group("HTMLAllCollection", all, {
    length: `print(all.length-n);a.appendChild(document.createElement('span'));print(all.length-n);a.remove();print(all.length-n);`,
    item: `print(all.item(String(n))===a,all.item('entry-a')===a,all.item('missing')===null,all.item()===null);`,
    namedItem: `const b=document.createElement('img');b.name='entry-a';document.body.appendChild(b);const both=all.namedItem('entry-a') as HTMLCollection;print(both.length,both[0]===a,both[1]===b);a.remove();print(both.length,all.namedItem('entry-a')===b);`,
    "[Symbol.iterator]": `const it=all[Symbol.iterator]();let seen=0;for(let i=0;i<=n;i++){if(it.next().value===a)seen++;}print(seen,it.next().done);`
  });
  for (const [name, setup, value] of [
    ["RadioNodeList", form, "list"],
    ["HTMLAllCollection", all, "all"],
    ["DOMStringList", "", "location.ancestorOrigins"]
  ]) {
    run(
      name,
      setup +
        `print(${value} instanceof ${name});try{Reflect.construct(${name},[]);}catch(e){print((e as Error).name);}`
    );
    run(
      name + ".prototype",
      setup +
        `print(Object.getPrototypeOf(${value})===${name}.prototype,${name}.prototype.constructor===${name});`
    );
  }
}
