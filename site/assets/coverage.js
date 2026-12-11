"use strict";

const snapshot = JSON.parse(document.getElementById("snapshot-data").textContent);
const byId = (id) => document.getElementById(id);

for (const explorer of document.querySelectorAll(".feature-explorer")) {
  const name = explorer.dataset.suite;
  const suite = snapshot[name];
  const cases = new Map(suite.results.map((item) => [item.id, item]));
  const features = suite.features.map((feature) => ({
    ...feature,
    search: `${feature.id} ${feature.name} ${feature.cases.join(" ")}`.toLowerCase()
  }));
  let initialized = false;

  function filter() {
    const query = byId(`${name}-query`).value.trim().toLowerCase();
    const category = byId(`${name}-category`).value;
    const state = byId(`${name}-state`).value;
    const fragment = document.createDocumentFragment();
    let count = 0;

    for (const feature of features) {
      if (
        (category !== "all" && category !== feature.category) ||
        (state !== "all" && state !== feature.status) ||
        !feature.search.includes(query)
      ) {
        continue;
      }

      const row = document.createElement("tr");
      row.dataset.feature = feature.id;
      const definition = row.insertCell();
      const link = document.createElement("a");
      link.href = feature.url;
      link.textContent = feature.name;
      definition.append(link);
      const id = document.createElement("small");
      id.textContent = feature.id;
      definition.append(id);
      row.insertCell().textContent = feature.category;
      const evidence = row.insertCell();
      const badge = document.createElement("span");
      badge.className = `badge ${feature.status}`;
      badge.textContent = {
        pass: "Passing cases",
        fail: "Failing cases",
        untested: "Untested"
      }[feature.status];
      evidence.append(badge);
      const note = document.createElement("small");
      note.textContent = feature.cases.length
        ? feature.cases
            .map((id) => `${id}: ${cases.get(id)?.status ?? "unknown"}`)
            .join("; ")
        : "No registered behavior case";
      evidence.append(note);
      fragment.append(row);
      count++;
    }

    byId(`${name}-table`).tBodies[0].replaceChildren(fragment);
    byId(`${name}-count`).textContent = `${count} / ${features.length} features`;
    byId(`${name}-empty`).hidden = count !== 0;
    initialized = true;
  }

  explorer.addEventListener("toggle", () => {
    if (explorer.open && !initialized) {
      filter();
    }
  });
  for (const key of ["query", "category", "state"]) {
    byId(`${name}-${key}`).addEventListener("input", filter);
  }
  byId(`${name}-reset`).addEventListener("click", () => {
    byId(`${name}-query`).value = "";
    byId(`${name}-category`).value = "all";
    byId(`${name}-state`).value = "all";
    filter();
  });
}

// Keep existing shared links to the old inventory section useful after its move.
if (location.hash === "#modules") {
  location.replace(new URL("coverage-modules.html#modules", location.href));
}
