import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// The table's row order is independent of the position of header and footer
// sections in the tree. Retain the collections across moves and removals.
export function tables(p: Probes) {
  const { group } = browserProbes(p);
  const table = `const t=document.createElement("table");document.body.appendChild(t);`;
  const sections =
    table +
    `const foot=document.createElement("tfoot"),body=document.createElement("tbody"),head=document.createElement("thead");
    t.append(foot,body,head);const f=document.createElement("tr"),b=document.createElement("tr"),h=document.createElement("tr");
    foot.append(f);body.append(b);head.append(h);`;
  const errors = `function attempt(fn:()=>void){try{fn();print("ok");}catch(e){print((e as Error).name);}}`;
  group("HTMLTableElement", table, {
    caption: `print(t.caption);const c=document.createElement("caption"),b=document.createElement("tbody");t.append(b);t.caption=c;print(t.firstChild===c,t.caption===c);t.caption=null;print(c.parentNode,t.caption);`,
    tHead:
      errors +
      `const h=document.createElement("thead"),b=document.createElement("tbody");t.append(b);print(t.tHead);t.tHead=h;print(t.tHead===h,t.firstChild===h);attempt(()=>{t.tHead=b;});print(t.tHead===h);t.tHead=null;print(h.parentNode);`,
    tFoot:
      errors +
      `const f=document.createElement("tfoot"),b=document.createElement("tbody");t.append(b);print(t.tFoot);t.tFoot=f;print(t.tFoot===f,t.lastChild===f);attempt(()=>{t.tFoot=b;});print(t.tFoot===f);t.tFoot=null;print(f.parentNode);`,
    tBodies: `const bodies=t.tBodies,b=document.createElement("tbody");print(bodies.length);t.append(b);print(t.tBodies===bodies,bodies.length,bodies[0]===b);b.remove();print(bodies.length);`,
    createCaption: `t.append("text");const c=t.createCaption();print(c.tagName,t.firstChild===c,t.createCaption()===c);`,
    createTHead: `t.innerHTML="<caption>A</caption><colgroup></colgroup><tbody></tbody>";const h=t.createTHead();print(h.tagName,h.previousElementSibling!.tagName,h.nextElementSibling!.tagName,t.createTHead()===h);`,
    createTFoot: `t.append(document.createElement("tbody"));const f=t.createTFoot();print(f.tagName,t.lastChild===f,t.createTFoot()===f);`,
    createTBody: `const a=t.createTBody(),f=document.createElement("tfoot");t.append(f);const b=t.createTBody();print(a===b,b.tagName,b.previousSibling===a,b.nextSibling===f);`,
    insertRow:
      errors +
      `const first=t.insertRow();print(first.tagName,first.parentElement!.tagName,t.rows.length);const before=t.insertRow(0);print(t.rows[0]===before,t.insertRow(-1).parentNode===first.parentNode);attempt(()=>t.insertRow(4));attempt(()=>t.insertRow(-2));`,
    deleteRow:
      errors +
      `attempt(()=>t.deleteRow(-1));const a=t.insertRow(),b=t.insertRow();t.deleteRow(-1);print(b.parentNode,t.rows[0]===a);t.deleteRow(0);print(t.rows.length);attempt(()=>t.deleteRow(0));`
  });
  for (const [name, tag] of [
    ["deleteCaption", "caption"],
    ["deleteTHead", "thead"],
    ["deleteTFoot", "tfoot"]
  ]) {
    group("HTMLTableElement", table, {
      [name]: `const a=document.createElement("${tag}"),b=document.createElement("${tag}");t.append(a,b);t.${name}();print(a.parentNode,t.firstChild===b);t.${name}();t.${name}();print(t.children.length);`
    });
  }
  group("HTMLTableElement", sections, {
    rows: `const rows=t.rows;print(rows.length,rows[0]===h,rows[1]===b,rows[2]===f);const direct=document.createElement("tr");t.prepend(direct);print(rows===t.rows,rows.length,rows[1]===direct);head.remove();print(rows.length,rows[0]===direct);
      print(t.insertRow(1).parentNode===body,t.insertRow().parentNode===foot);
      const nested=document.createElement("table");b.insertCell().append(nested);nested.insertRow();print(rows.length);`
  });
  group("HTMLTableSectionElement", sections, {
    rows: `const rows=body.rows;print(rows.length,rows[0]===b);body.append(f);print(rows===body.rows,rows.length,rows[1]===f,foot.rows.length);`,
    insertRow:
      errors +
      `const a=body.insertRow(0);print(a.tagName,a.nextSibling===b);print(body.insertRow().previousSibling===b);attempt(()=>body.insertRow(-2));attempt(()=>body.insertRow(4));`,
    deleteRow:
      errors +
      `body.deleteRow(-1);print(b.parentNode,body.rows.length);attempt(()=>body.deleteRow(-1));attempt(()=>body.deleteRow(0));`
  });
  const cells =
    sections +
    `const th=document.createElement("th"),td=document.createElement("td");b.append(th,"text",td);`;
  group("HTMLTableRowElement", cells, {
    cells: `const list=b.cells;print(list.length,list[0]===th,list[1]===td);th.remove();print(list===b.cells,list.length,list[0]===td);`,
    rowIndex: `print(f.rowIndex,b.rowIndex,h.rowIndex);head.remove();print(h.rowIndex,b.rowIndex);b.remove();print(b.rowIndex);`,
    sectionRowIndex: `print(f.sectionRowIndex,b.sectionRowIndex);body.prepend(f);print(b.sectionRowIndex);body.remove();print(b.sectionRowIndex);b.remove();print(b.sectionRowIndex);`,
    insertCell:
      errors +
      `const c=b.insertCell(1);print(c.tagName,c.nextSibling===td,b.cells.length);print(b.insertCell(-1).previousSibling===td);attempt(()=>b.insertCell(5));attempt(()=>b.insertCell(-2));`,
    deleteCell:
      errors +
      `b.deleteCell(-1);print(td.parentNode,b.cells.length);b.deleteCell(0);print(th.parentNode,b.cells.length);attempt(()=>b.deleteCell(-1));attempt(()=>b.deleteCell(0));`
  });
  group("HTMLTableCellElement", cells, {
    cellIndex: `print(th.cellIndex,td.cellIndex);b.prepend(td);print(th.cellIndex,td.cellIndex);th.remove();print(th.cellIndex);`
  });
}
