import { programs } from "./api.ts";

// Each mutation is observed through the resulting tree or a retained collection.
function table(members: string[], body: string) {
  programs.push({
    features: members.map(
      (member) =>
        `DOM ${member.includes("(") ? "method" : "attribute"}/HTMLTable${member}`
    ),
    body: `const t=document.createElement("table");\n${body}`,
    expected: "true"
  });
}

for (const [suffix, property, tag] of [
  ["Caption", "caption", "caption"],
  ["THead", "tHead", "thead"],
  ["TFoot", "tFoot", "tfoot"]
]) {
  table(
    [`Element.create${suffix}()`, `Element.${property}`, `Element.delete${suffix}()`],
    `
    const part=t.create${suffix}();
    const unique=t.create${suffix}()===part && t.${property}===part && part.localName==="${tag}" && part.parentNode===t;
    t.delete${suffix}();
    print(unique && t.${property}===null && part.parentNode===null);`
  );
}
table(
  ["Element.tBodies", "Element.createTBody()"],
  `
  const bodies=t.tBodies;
  const first=t.createTBody(); const second=t.createTBody();
  print(bodies.length===2 && bodies[0]===first && bodies[1]===second && first.nextSibling===second);`
);
for (const [owner, target] of [
  ["Element", "t"],
  ["SectionElement", "t.createTBody()"]
]) {
  table(
    [`${owner}.rows`, `${owner}.insertRow(index)`, `${owner}.deleteRow(index)`],
    `
    const target=${target}; const rows=target.rows;
    const last=target.insertRow(-1); const first=target.insertRow(0);
    const ordered=rows.length===2 && rows[0]===first && rows[1]===last;
    target.deleteRow(-1);
    print(ordered && rows.length===1 && rows[0]===first && last.parentNode===null);`
  );
}
table(
  [
    "RowElement.cells",
    "RowElement.insertCell(index)",
    "RowElement.deleteCell(index)",
    "CellElement.cellIndex"
  ],
  `
  const row=t.insertRow(-1); const cells=row.cells;
  const last=row.insertCell(-1); const first=row.insertCell(0);
  const ordered=cells.length===2 && cells[0]===first && last.cellIndex===1;
  row.deleteCell(0);
  print(ordered && first.cellIndex===-1 && last.cellIndex===0 && cells.length===1 && cells[0]===last);`
);
table(
  ["RowElement.rowIndex", "RowElement.sectionRowIndex"],
  `
  const row=t.createTBody().insertRow(-1);
  t.createTHead().insertRow(-1);
  print(row.rowIndex===1 && row.sectionRowIndex===0);`
);
for (const [owner, tag, prop, max] of [
  ["Cell", "td", "colSpan", 1000],
  ["Cell", "td", "rowSpan", 65534],
  ["Col", "col", "span", 1000]
]) {
  table(
    [`${owner}Element.${prop}`],
    `
    const el=document.createElement("${tag}");
    el.setAttribute("${String(prop).toLowerCase()}","99999");
    const capped=el.${prop}===${max};
    el.${prop}=3;
    print(capped && el.getAttribute("${String(prop).toLowerCase()}")==="3");`
  );
}
table(
  ["CellElement.scope"],
  `
  const th=document.createElement("th"); th.scope="COL";
  const normalized=th.scope==="col";
  th.setAttribute("scope","other"); print(normalized && th.scope==="");`
);
