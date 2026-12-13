"use strict";

const snapshot = JSON.parse(document.getElementById("snapshot-data").textContent);
const byId = (id) => document.getElementById(id);

const evidenceKinds = {
  runtime: "Runtime",
  types: "Type checks only",
  rejection: "Rejection only",
  none: "No direct case"
};

function evidenceKind(feature, cases) {
  const targets = feature.cases.map((id) => cases.get(id)?.backends ?? {});
  if (
    targets.some(
      (target) => "zx" in target || "portable" in target || "native" in target
    )
  ) {
    return "runtime";
  }
  if (targets.some((target) => target.reference === "pass")) {
    return "types";
  }
  if (targets.some((target) => target.reference === "reject")) {
    return "rejection";
  }
  return "none";
}

for (const explorer of document.querySelectorAll(".feature-explorer")) {
  const name = explorer.dataset.suite;
  const suite = snapshot[name];
  const cases = new Map(suite.results.map((item) => [item.id, item]));
  const features = suite.features.map((feature) => ({
    ...feature,
    kind: name === "typescript" ? evidenceKind(feature, cases) : null,
    search: `${feature.id} ${feature.name} ${feature.cases.join(" ")}`.toLowerCase()
  }));
  let kindFilter;
  if (name === "typescript") {
    const label = document.createElement("label");
    label.textContent = "Direct evidence";
    kindFilter = document.createElement("select");
    kindFilter.id = "typescript-kind";
    kindFilter.add(new Option("All evidence", "all"));
    const counts = [];
    for (const [kind, title] of Object.entries(evidenceKinds)) {
      const n = features.filter((item) => item.kind === kind).length;
      if (!n) {
        continue;
      }
      counts.push(`${n.toLocaleString("en-US")} ${title.toLowerCase()}`);
      kindFilter.add(new Option(`${title} (${n})`, kind));
    }
    label.append(kindFilter);
    byId("typescript-reset").before(label);
    const note = document.createElement("p");
    note.id = "typescript-evidence";
    note.textContent = `Direct evidence by feature · ${counts.join(" · ")}. Features with multiple case types appear once, with runtime cases first.`;
    explorer.before(note);
    kindFilter.addEventListener("input", filter);
  }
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
        (kindFilter &&
          kindFilter.value !== "all" &&
          feature.kind !== kindFilter.value) ||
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
      if (name === "mui") {
        const preview = document.createElement("a");
        preview.href = materialPage(feature.id);
        preview.textContent = "Try live example";
        definition.append(preview);
      }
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
      if (feature.kind) {
        const kind = document.createElement("small");
        kind.textContent = evidenceKinds[feature.kind];
        evidence.append(kind);
      }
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
    byId(`${name}-count`).textContent =
      `${count} / ${features.length} ${name === "javascript" ? "eligible Test262 files" : "features"}`;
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
    if (kindFilter) {
      kindFilter.value = "all";
    }
    filter();
  });
}

// Keep existing shared links to the old inventory section useful after its move.
if (location.hash === "#modules") {
  location.replace(`/modules${location.search}#modules`);
}

function conformanceExplorer() {
  const explorer = byId("conformance-cases");
  const query = byId("conformance-query");
  const suite = byId("conformance-suite");
  const state = byId("conformance-state");
  const count = byId("conformance-count");
  const names = new Map(
    Array.from(suite.options, (option) => [option.value, option.text])
  );
  const statuses = { pass: "Passed", fail: "Failed", unresolved: "Unresolved" };
  let defaultState = state.value;
  let cases;
  let loading = false;

  function evidence(name, result) {
    const lines = [];
    if (result.reference === "core-js") {
      lines.push("Reference · core-js");
    }
    if (
      (name === "typescript" || name === "invalid") &&
      result.status === "fail" &&
      result.observed
    ) {
      lines.push(
        result.expected === "accept"
          ? "Unexpected rejection"
          : result.observed === "accept"
            ? "Unexpected acceptance"
            : "Different or missing error code"
      );
    }
    if (result.expected !== undefined) {
      const label = name === "test262" ? "Expected assertions" : "Expected";
      lines.push(`${label} ${JSON.stringify(result.expected)}`);
    }
    if (result.observed !== undefined) {
      lines.push(`Observed ${JSON.stringify(result.observed)}`);
    }
    if (result.backends) {
      lines.push(
        Object.entries(result.backends)
          .map(([key, value]) => `${key} ${value}`)
          .join(" · ")
      );
    }
    if (result.detail) {
      lines.push(result.detail);
    }
    if (result.source) {
      lines.push(result.source);
    }
    if (name === "html" && !lines.length) {
      lines.push("Decoded text matched");
    }
    if (name === "css" && !lines.length) {
      lines.push(
        result.comparison === "channels"
          ? "Validity and RGBA matched"
          : "Validity matched"
      );
    }
    return lines.join("\n");
  }

  function filter() {
    if (!cases) {
      return;
    }
    const fragment = document.createDocumentFragment();
    const term = query.value.trim().toLowerCase();
    let n = 0;
    for (const item of cases) {
      if (suite.value !== "all" && suite.value !== item.name) {
        continue;
      }
      if (
        state.value !== "all" &&
        state.value !== item.status &&
        state.value !== item.phase &&
        !(state.value === "issues" && item.status !== "pass")
      ) {
        continue;
      }
      if (!item.search.includes(term)) {
        continue;
      }
      const row = document.createElement("tr");
      const identity = row.insertCell();
      const title = document.createElement(item.url ? "a" : "span");
      title.textContent = item.id;
      if (item.url) {
        title.href = item.url;
      }
      const profile = document.createElement("small");
      profile.textContent = names.get(item.name);
      identity.append(title, profile);
      const badge = document.createElement("span");
      badge.className = `badge ${item.status === "unresolved" ? "in-progress" : item.status}`;
      badge.textContent = statuses[item.status];
      row.insertCell().append(badge);
      row.insertCell().textContent = item.evidence;
      fragment.append(row);
      n++;
    }
    const tbody = byId("conformance-results").tBodies[0];
    tbody.replaceChildren(fragment);
    tbody.parentElement.parentElement.scrollTop = 0;
    count.textContent = `${n.toLocaleString("en-US")} of ${cases.length.toLocaleString("en-US")} cases`;
  }
  explorer.addEventListener("toggle", async () => {
    if (!explorer.open || cases || loading) {
      return;
    }
    loading = true;
    count.textContent = "Loading case results…";
    try {
      const response = await fetch(byId("conformance-download").href);
      if (!response.ok) {
        throw Error(response.statusText);
      }
      const report = await response.json();
      cases = report.suites.flatMap(({ name, results }) => {
        const pin = report.sources[name === "css" || name === "html" ? "wpt" : name];
        const base = pin && `https://github.com/${pin.repo}/blob/${pin.revision}/`;
        return results.map((result) => {
          const text = evidence(name, result);
          return {
            name,
            id: result.id,
            status: result.status,
            phase:
              result.status === "fail" && result.backends
                ? result.backends.compiler
                  ? "compiler"
                  : "runtime"
                : null,
            evidence: text,
            url:
              base &&
              base +
                (name === "html"
                  ? "html/syntax/parsing/named-character-references-data.js"
                  : result.id),
            search: `${result.id} ${text}`.toLowerCase()
          };
        });
      });
      if (cases.every((item) => item.status === "pass")) {
        defaultState = "all";
        if (state.value === "issues") {
          state.value = defaultState;
        }
      }
      filter();
    } catch {
      count.textContent = "Could not load case results. Reopen to retry.";
    } finally {
      loading = false;
    }
  });
  for (const control of [query, suite, state]) {
    control.addEventListener("input", filter);
  }
  byId("conformance-reset").addEventListener("click", () => {
    query.value = "";
    suite.value = "all";
    state.value = defaultState;
    filter();
  });
}

conformanceExplorer();
