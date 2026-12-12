"use strict";

const byId = (id) => document.getElementById(id);
const categoryFilter = byId("module-category");
const categories = new Map();
const modules = [...document.querySelectorAll("#module-table tbody tr")].map((row) => {
  const category = row.querySelector(".module-category").textContent.trim();
  categories.set(category, (categories.get(category) ?? 0) + 1);
  return { row, category, search: row.textContent.toLowerCase() };
});

for (const category of [...categories.keys()].sort()) {
  categoryFilter.add(new Option(`${category} (${categories.get(category)})`, category));
}

function filterModules() {
  const query = byId("module-query").value.trim().toLowerCase();
  const category = categoryFilter.value;
  const state = byId("module-state").value;
  let count = 0;

  for (const module of modules) {
    const show =
      (category === "all" || module.category === category) &&
      (state === "all" || module.row.dataset.state === state) &&
      module.search.includes(query);
    module.row.hidden = !show;
    if (show) {
      count++;
    }
  }

  byId("module-count").textContent = `${count} / ${modules.length} modules`;
  byId("modules-empty").hidden = count !== 0;
}

for (const key of ["query", "category", "state"]) {
  byId(`module-${key}`).addEventListener("input", filterModules);
}
byId("module-reset").addEventListener("click", () => {
  byId("module-query").value = "";
  categoryFilter.value = "all";
  byId("module-state").value = "all";
  filterModules();
});
filterModules();
byId("module-controls").hidden = false;
