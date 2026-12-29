"use strict";

const byId = (id) => document.getElementById(id);

// Keep the selected suite visible in the horizontal phone navigation.
const currentReport = document.querySelector(".section-nav [aria-current]");
if (currentReport) {
  const reports = currentReport.parentElement;
  reports.scrollLeft =
    currentReport.offsetLeft -
    reports.offsetLeft -
    (reports.clientWidth - currentReport.offsetWidth) / 2;
}

function galleryPage(library, component) {
  const slug = component.replace(/([a-z])([A-Z])/g, "$1-$2").toLowerCase();
  return `/${library}/${slug}`;
}

// Fragments never reach Cloudflare. Route old bookmarks from the index using
// the same set of pages as the visible navigation, including in-page changes.
function followFragment() {
  const id = location.hash.slice(1);
  if (!id) {
    return;
  }
  const target = byId(id);
  if (target) {
    const details = target.closest("details");
    if (details && !details.open) {
      details.open = true;
      target.scrollIntoView();
    }
    return;
  }
  if (!document.querySelector(".standards-grid")) {
    return;
  }
  const query = location.search;
  if (id === "modules") {
    location.replace(`/modules${query}#modules`);
  } else if (id === "mui") {
    location.replace(`/mui${query}`);
  } else if (/^mui\/[A-Za-z]+$/.test(id)) {
    location.replace(galleryPage("mui", id.slice(4)) + query);
  } else {
    const slug = id.split("-")[0];
    const page = Array.from(
      document.querySelectorAll(".standards-grid a, .section-nav a")
    ).find((link) => link.pathname === `/coverage/${slug}`);
    if (page) {
      const fragment = id === slug || id === "mui-evidence" ? "" : location.hash;
      location.replace(page.pathname + query + fragment);
    }
  }
}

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

function appendCaseEvidence(evidence, caseIds, cases, query) {
  if (!caseIds.length) {
    const note = document.createElement("small");
    note.textContent = "No registered behavior case";
    evidence.append(note);
    return;
  }
  const matching = query
    ? caseIds.filter((id) => id.toLowerCase().includes(query))
    : [];
  const ids = matching.length ? matching : caseIds;
  const details = document.createElement("details");
  const summary = document.createElement("summary");
  summary.textContent = `${ids.length.toLocaleString("en-US")} ${ids.length === 1 ? "case" : "cases"}`;
  if (ids.length !== caseIds.length) {
    summary.textContent += ` matching your search`;
  }
  details.append(summary);
  // One API can have hundreds of inputs. Only construct the individual
  // results when opened, and keep a case-ID search focused on its hits.
  details.addEventListener("toggle", () => {
    if (!details.open || details.childElementCount > 1) {
      return;
    }
    const list = document.createElement("ul");
    for (const id of ids) {
      const result = cases.get(id);
      const item = document.createElement("li");
      const title = document.createElement("strong");
      title.textContent = `${id} · ${result.status}`;
      item.append(title);
      if (result.backends) {
        const outcomes = document.createElement("small");
        outcomes.textContent = Object.entries(result.backends)
          .map(([backend, outcome]) => `${backend} ${outcome}`)
          .join(" · ");
        item.append(outcomes);
      }
      if (result.assertions) {
        if (result.expected !== undefined) {
          const engine =
            {
              "core-js": "V8 with core-js",
              jsc: "JavaScriptCore",
              engine262: "engine262"
            }[result.reference] ??
            result.reference ??
            "V8";
          const reference = document.createElement("small");
          reference.textContent = `Reference · ${engine} · expected ${result.expected}`;
          item.append(reference);
        }
        const labels = { zx: "ZX", native: "Native", portable: "Portable web" };
        const counts = Object.entries(labels)
          .filter(([key]) => Number.isSafeInteger(result.assertions[key]))
          .map(([key, label]) => `${label} ${result.assertions[key]}`);
        if (counts.length) {
          const assertions = document.createElement("small");
          assertions.textContent = `SameValue assertions · ${counts.join(" · ")}`;
          item.append(assertions);
        }
      }
      if (result.detail) {
        const detail = document.createElement("small");
        detail.textContent = result.detail;
        item.append(detail);
      }
      list.append(item);
    }
    details.append(list);
  });
  evidence.append(details);
  if (matching.length && matching.length <= 3) {
    details.open = true;
  }
}

// Links from cards and summary tables must open the same selection as the controls.
function restoreFilters(name, keys) {
  const url = new URL(location.href);
  for (const key of keys) {
    const input = byId(`${name}-${key}`);
    const value = url.searchParams.get(key);
    if (
      input &&
      value &&
      (!input.options ||
        Array.from(input.options).some((option) => option.value === value))
    ) {
      input.value = value;
    }
  }
}

function shareFilters(name, keys, anchor) {
  const url = new URL(location.href);
  for (const key of keys) {
    const value = byId(`${name}-${key}`)?.value;
    if (
      value &&
      (value !== "all" ||
        key === "query" ||
        (name === "conformance" && key === "state"))
    ) {
      url.searchParams.set(key, value);
    } else {
      url.searchParams.delete(key);
    }
  }
  url.hash = anchor;
  history.replaceState(null, "", url);
}

async function fetchEvidence(url) {
  const response = await fetch(url);
  if (!response.ok) {
    throw Error(`HTTP ${response.status}`);
  }
  return response.json();
}

async function loadRows(report, keys = Object.keys(report.shards)) {
  const batches = await Promise.all(
    keys.map((key) => Promise.all(report.shards[key].map(fetchEvidence)))
  );
  // Leave the manifest intact if a request fails so a retry can reuse it.
  keys.forEach((key, index) => {
    report[key] = batches[index].flat();
    delete report.shards[key];
  });
  if (!Object.keys(report.shards).length) {
    delete report.shards;
  }
  return report;
}

async function featureExplorer(explorer) {
  const name = explorer.dataset.suite;
  let snapshot = JSON.parse(byId("snapshot-data").textContent);
  const keys = ["query", "category", "state", "kind", "depth", "outcome"];
  restoreFilters(name, keys);
  let androidReport;
  if (snapshot.android_report) {
    const url = snapshot.android_report;
    let pending, download;
    // The explorer needs only the inventory. Probes and captures belong to the export.
    androidReport = () =>
      (pending ??= fetchEvidence(url)
        .then((report) => loadRows(report, ["results"]))
        .catch((error) => {
          pending = undefined;
          throw error;
        }));
    byId("android-download").addEventListener("click", async (event) => {
      event.preventDefault();
      try {
        const report = await (download ??= androidReport()
          .then(loadRows)
          .catch((error) => {
            download = undefined;
            throw error;
          }));
        const file = new Blob([JSON.stringify(report)], { type: "application/json" });
        const link = document.createElement("a");
        link.download = "android-coverage.json";
        link.href = URL.createObjectURL(file);
        link.click();
        setTimeout(() => URL.revokeObjectURL(link.href), 60000);
      } catch (error) {
        byId("android-download").textContent =
          `Download failed (${error.message}). Retry`;
      }
    });
  }
  if (!explorer.open) {
    await new Promise((resolve) => {
      function opened() {
        if (explorer.open) {
          explorer.removeEventListener("toggle", opened);
          resolve();
        }
      }
      explorer.addEventListener("toggle", opened);
    });
  }
  if (androidReport) {
    const report = await androidReport();
    const kinds = {
      type: "Types",
      constructor: "Constructors",
      method: "Methods",
      field: "Fields"
    };
    snapshot = {
      android: {
        features: report.results.map((row) => ({
          id: row.id,
          name: row.name,
          category: kinds[row.kind],
          status: row.status,
          cases: row.backends ? [row.id] : []
        })),
        results: report.results
          .filter((row) => row.backends)
          .map((row) => ({
            id: row.id,
            status: row.status,
            backends: row.backends,
            detail:
              row.detail ??
              "SDK constant value compared with javac on the pinned android.jar."
          }))
      },
      measurements: { android: {} },
      groups: {}
    };
  } else {
    await loadRows(snapshot[name]);
  }
  const suite = snapshot[name];
  const depth = byId(`${name}-depth`);
  const groups = new Map(
    Object.entries(snapshot.groups ?? {}).map(([key, group]) => [
      key,
      new Set(group.indices)
    ])
  );
  const gallery = document.querySelector(`.report-links a[href="/${name}"]`);
  // Grouped inventories can share a score while documenting each module separately.
  const moduleDocs = new Map(
    Array.from(document.querySelectorAll(".inventory a[data-module]"), (link) => [
      link.dataset.module,
      link.href
    ])
  );
  const cases = new Map(suite.results.map((item) => [item.id, item]));
  const features = suite.features.map((feature, index) => ({
    index,
    ...feature,
    url: moduleDocs.get(feature.category) ?? feature.url,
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
  restoreFilters(name, ["kind"]);
  let initialized = false;
  const pageSize = 100;
  const total = byId(`${name}-count`);
  let pager;
  if (features.length > pageSize) {
    const previous = document.createElement("button");
    const next = document.createElement("button");
    previous.type = next.type = "button";
    previous.textContent = "Previous";
    next.textContent = "Next";
    for (const button of [previous, next]) {
      button.setAttribute("aria-controls", `${name}-table`);
    }
    total.after(previous, next);
    pager = { previous, next, start: 0 };
    previous.addEventListener("click", () => render(pager.start - pageSize));
    next.addEventListener("click", () => render(pager.start + pageSize));
  }

  // A page turn reuses the filtered inventory and the distinct case IDs.
  let query, selection, matches;
  function filter(event) {
    if (event) {
      shareFilters(name, keys, explorer.id);
    }
    query = byId(`${name}-query`).value.trim().toLowerCase();
    const category = byId(`${name}-category`).value;
    const state = byId(`${name}-state`).value;
    const kind = kindFilter?.value ?? "all";
    const selectedGroup = groups.get(depth?.value);
    const [target, outcome] = byId(`${name}-outcome`).value.split(":");
    const changed = snapshot.measurements[name].comparison?.[depth?.value];
    const ids = Array.isArray(changed) ? new Set(changed) : null;
    matches = target !== "all" || ids ? new Set() : null;
    selection = features.filter((feature) => {
      if (
        (selectedGroup && !selectedGroup.has(feature.index)) ||
        (category !== "all" && category !== feature.category) ||
        (state !== "all" && state !== feature.status) ||
        (kind !== "all" && kind !== feature.kind) ||
        !feature.search.includes(query)
      ) {
        return false;
      }
      if (!matches) {
        return true;
      }
      let included = false;
      for (const id of feature.cases) {
        if (ids && !ids.has(id)) {
          continue;
        }
        const result = cases.get(id);
        if (
          outcome
            ? result.backends?.[target] === outcome
            : target === "all" || result.status === target
        ) {
          matches.add(id);
          included = true;
        }
      }
      return included;
    });
    render(0);
  }

  function render(start) {
    const count = selection.length;
    const fragment = document.createDocumentFragment();
    for (const feature of selection.slice(start, start + pageSize)) {
      const selectedCases = matches
        ? feature.cases.filter((id) => matches.has(id))
        : feature.cases;
      const row = document.createElement("tr");
      row.dataset.feature = feature.id;
      const definition = row.insertCell();
      const link = document.createElement("a");
      if (name === "android") {
        const type = feature.id.split("#")[0].replaceAll("$", ".");
        link.href = `https://developer.android.com/reference/${type}`;
      } else if (name === "cui" && !feature.id.startsWith("upstream/")) {
        link.href = galleryPage(name, feature.id);
      } else {
        link.href = feature.url;
      }
      link.textContent = feature.name;
      definition.append(link);
      const id = document.createElement("small");
      id.textContent = feature.id;
      definition.append(id);
      if (gallery && name !== "cui" && feature.cases.length) {
        const preview = document.createElement("a");
        preview.href = galleryPage(name, feature.id);
        preview.textContent = "Try live example";
        definition.append(preview);
      }
      row.insertCell().textContent = feature.category;
      const evidence = row.insertCell();
      const badge = document.createElement("span");
      badge.className = `badge ${feature.status}`;
      badge.textContent = {
        pass: "Passed",
        fail: "Failing",
        untested: "Untested"
      }[feature.status];
      evidence.append(badge);
      if (feature.kind) {
        const kind = document.createElement("small");
        kind.textContent = evidenceKinds[feature.kind];
        evidence.append(kind);
      }
      appendCaseEvidence(evidence, selectedCases, cases, query);
      fragment.append(row);
    }

    const table = byId(`${name}-table`);
    // Reset the scroll position before replacing rows to avoid forcing a layout.
    if (pager) {
      table.closest(".coverage-list").scrollTop = 0;
    }
    table.tBodies[0].replaceChildren(fragment);
    total.textContent = `${matches ? matches.size.toLocaleString("en-US") + " cases · " : ""}${count} / ${features.length} ${name === "javascript" ? "Test262 files and API entries" : "features"}`;
    if (pager) {
      pager.start = start;
      pager.previous.hidden = pager.next.hidden = count <= pageSize;
      pager.previous.disabled = start === 0;
      pager.next.disabled = start + pageSize >= count;
      if (count > pageSize) {
        total.textContent += ` · Showing ${start + 1}–${Math.min(start + pageSize, count)}`;
      }
    }
    byId(`${name}-empty`).hidden = count !== 0;
    initialized = true;
  }

  explorer.addEventListener("toggle", () => {
    if (explorer.open && !initialized) {
      filter();
    }
  });
  for (const key of ["query", "category", "state", "outcome"]) {
    byId(`${name}-${key}`).addEventListener("input", filter);
  }
  depth?.addEventListener("input", filter);
  byId(`${name}-reset`).addEventListener("click", (event) => {
    if (depth) {
      depth.value = "all";
    }
    byId(`${name}-query`).value = "";
    byId(`${name}-category`).value = "all";
    byId(`${name}-state`).value = "all";
    byId(`${name}-outcome`).value = "all";
    if (kindFilter) {
      kindFilter.value = "all";
    }
    filter(event);
  });
  if (explorer.open) {
    filter();
  }
}

for (const explorer of document.querySelectorAll(".feature-explorer")) {
  featureExplorer(explorer).catch((error) => {
    byId(`${explorer.dataset.suite}-count`).textContent =
      `Could not load evidence: ${error.message}. Reload to retry.`;
  });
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
  const keys = ["suite", "state", "query"];
  restoreFilters("conformance", keys);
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

  function filter(event) {
    if (event) {
      shareFilters("conformance", keys, explorer.id);
    }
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
  byId("conformance-reset").addEventListener("click", (event) => {
    query.value = "";
    suite.value = "all";
    state.value = defaultState;
    filter(event);
  });
}

function initCodeTabs() {
  const LANG_KEY = "ziran-example-language";
  const LANG_ALIASES = { tsx: "ts", c99: "c", py: "python" };
  const normalize = (raw) => LANG_ALIASES[raw] || raw;
  const readLang = () => {
    try {
      const raw = localStorage.getItem(LANG_KEY);
      return raw ? normalize(raw) : "";
    } catch {
      return "";
    }
  };
  const saveLang = (lang) => {
    try {
      localStorage.setItem(LANG_KEY, normalize(lang));
    } catch {
      /* Storage may be unavailable in private windows. */
    }
  };

  const blocks = [...document.querySelectorAll("[data-code-tabs]")];
  if (!blocks.length) {
    return;
  }
  const syncers = [];
  for (const block of blocks) {
    const tabs = [...block.querySelectorAll('[role="tab"]')];
    if (!tabs.length) {
      continue;
    }
    const copyBtn = block.querySelector("[data-copy]");
    const sourceLink = block.querySelector("[data-source-link]");
    let activeTab = tabs[0];
    let copyTimer;

    function selectTab(tab, persist) {
      clearTimeout(copyTimer);
      activeTab = tab;
      for (const item of tabs) {
        const selected = item === tab;
        item.setAttribute("aria-selected", String(selected));
        item.tabIndex = selected ? 0 : -1;
        const panel = byId(item.getAttribute("aria-controls"));
        if (panel) {
          panel.hidden = !selected;
        }
      }
      if (sourceLink && tab.dataset.source) {
        sourceLink.href = tab.dataset.source;
      }
      if (copyBtn) {
        copyBtn.textContent = "Copy";
      }
      if (persist) {
        tab.scrollIntoView({ block: "nearest", inline: "nearest" });
        if (tab.dataset.lang) {
          const normalized = normalize(tab.dataset.lang);
          saveLang(normalized);
          for (const sync of syncers) {
            sync(normalized, block);
          }
        }
      }
    }

    syncers.push((lang, origin) => {
      if (origin === block) {
        return;
      }
      const match = tabs.find((tab) => normalize(tab.dataset.lang) === lang);
      if (match) {
        selectTab(match, false);
      }
    });

    for (const [index, tab] of tabs.entries()) {
      tab.addEventListener("click", () => selectTab(tab, true));
      tab.addEventListener("keydown", (event) => {
        const next = {
          ArrowRight: index + 1,
          ArrowLeft: index - 1,
          Home: 0,
          End: tabs.length - 1
        }[event.key];
        if (next === undefined) {
          return;
        }
        event.preventDefault();
        const target = tabs[(next + tabs.length) % tabs.length];
        target.focus();
        selectTab(target, true);
      });
    }

    const saved = readLang();
    const initial =
      (saved && tabs.find((tab) => normalize(tab.dataset.lang) === saved)) || tabs[0];
    selectTab(initial, false);

    if (copyBtn) {
      copyBtn.addEventListener("click", async () => {
        const panel = byId(activeTab.getAttribute("aria-controls"));
        if (!panel) {
          return;
        }
        try {
          await navigator.clipboard.writeText(panel.textContent || "");
          copyBtn.textContent = "Copied";
        } catch {
          copyBtn.textContent = "Copy failed";
        }
        clearTimeout(copyTimer);
        copyTimer = setTimeout(() => {
          copyBtn.textContent = "Copy";
        }, 1600);
      });
    }
  }
}

initCodeTabs();
if (byId("conformance-cases")) {
  conformanceExplorer();
}
followFragment();
addEventListener("hashchange", followFragment);
