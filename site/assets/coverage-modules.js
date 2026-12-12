"use strict";

const byId = (id) => document.getElementById(id);
const categoryFilter = byId("module-category");
const table = byId("module-table");
const categories = new Map();
const modules = [...document.querySelectorAll("#module-table tbody tr")].map((row) => {
  const category = row.querySelector(".module-category").textContent.trim();
  const search = [...row.cells]
    .filter((cell) => !cell.classList.contains("security-cell"))
    .map((cell) => cell.textContent)
    .join(" ")
    .toLowerCase();
  categories.set(category, (categories.get(category) ?? 0) + 1);
  return { row, category, search, securitySearch: row.textContent.toLowerCase() };
});

for (const category of [...categories.keys()].sort()) {
  categoryFilter.add(new Option(`${category} (${categories.get(category)})`, category));
}

function filterModules() {
  const query = byId("module-query").value.trim().toLowerCase();
  const category = categoryFilter.value;
  const state = byId("module-state").value;
  const security = category === "Cryptography";
  let count = 0;

  for (const module of modules) {
    const show =
      (category === "all" || module.category === category) &&
      (state === "all" || module.row.dataset.state === state) &&
      (security ? module.securitySearch : module.search).includes(query);
    module.row.hidden = !show;
    if (show) {
      count++;
    }
  }

  table.classList.toggle("security", security);
  table.hidden = count === 0;
  byId("post-quantum").hidden = !security || !count;
  byId("assessment-notes").hidden = !security || !count;
  table.setAttribute(
    "aria-labelledby",
    security ? "assessment-title" : "modules-title"
  );
  byId("module-count").textContent = `${count} / ${modules.length} modules`;
  byId("modules-empty").hidden = count !== 0;
}

function updateCategory() {
  if (location.hash === "#post-quantum" && categoryFilter.value !== "Cryptography") {
    history.replaceState(null, "", location.pathname + location.search);
  }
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
    byId("module-controls").scrollIntoView();
  }
}

byId("module-query").addEventListener("input", filterModules);
byId("module-state").addEventListener("input", filterModules);
categoryFilter.addEventListener("input", updateCategory);
byId("module-reset").addEventListener("click", () => resetFilters("all"));
window.addEventListener("hashchange", openLinkedAssessment);
byId("module-controls").hidden = false;
filterModules();
openLinkedAssessment();
