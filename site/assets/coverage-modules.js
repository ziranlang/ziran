"use strict";

const byId = (id) => document.getElementById(id);
const categoryFilter = byId("module-category");
const assessment = byId("post-quantum");
const categories = new Map();
const modules = [...document.querySelectorAll("#module-table tbody tr")].map((row) => {
  const category = row.querySelector(".module-category").textContent.trim();
  const guidance = byId(`pq-${row.dataset.module}`);
  categories.set(category, (categories.get(category) ?? 0) + 1);
  return { row, category, guidance, search: row.textContent.toLowerCase() };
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
    if (module.guidance) {
      module.guidance.hidden = !show;
    }
    if (show) {
      count++;
    }
  }

  assessment.hidden = !assessment.querySelector("tbody tr:not([hidden])");
  byId("module-count").textContent = `${count} / ${modules.length} modules`;
  byId("modules-empty").hidden = count !== 0;
}

function updateCategory() {
  assessment.open = categoryFilter.value === "Cryptography";
  filterModules();
}

function resetFilters(category) {
  byId("module-query").value = "";
  byId("module-state").value = "all";
  categoryFilter.value = category;
  updateCategory();
}

function openLinkedAssessment() {
  if (location.hash === "#post-quantum") {
    resetFilters("Cryptography");
    assessment.scrollIntoView();
  }
}

byId("module-query").addEventListener("input", filterModules);
byId("module-state").addEventListener("input", filterModules);
categoryFilter.addEventListener("input", updateCategory);
byId("module-reset").addEventListener("click", () => resetFilters("all"));
window.addEventListener("hashchange", openLinkedAssessment);
byId("module-controls").hidden = false;
updateCategory();
openLinkedAssessment();
