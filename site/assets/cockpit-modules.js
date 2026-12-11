"use strict";

const byId = (id) => document.getElementById(id);
const rows = [...document.querySelectorAll("#module-table tbody tr")];

function filterModules() {
  const query = byId("module-query").value.trim().toLowerCase();
  const state = byId("module-state").value;
  let count = 0;

  for (const row of rows) {
    const show =
      (state === "all" || row.dataset.state === state) &&
      row.textContent.toLowerCase().includes(query);
    row.hidden = !show;
    if (show) {
      count++;
    }
  }

  byId("module-count").textContent = `${count} / ${rows.length} modules`;
  byId("modules-empty").hidden = count !== 0;
}

for (const key of ["query", "state"]) {
  byId(`module-${key}`).addEventListener("input", filterModules);
}
byId("module-reset").addEventListener("click", () => {
  byId("module-query").value = "";
  byId("module-state").value = "all";
  filterModules();
});
filterModules();
byId("module-controls").hidden = false;
