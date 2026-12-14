"use strict";

// Keep only one page of evidence in the DOM, even for full upstream corpora.
async function showObservations() {
  const get = (key) => document.getElementById(`behavior-${key}`);
  const controls = ["suite", "state", "target", "query"];
  const url = new URL(location.href);
  for (const key of controls) {
    const value = url.searchParams.get(key);
    const input = get(key);
    if (
      value &&
      (!input.options || Array.from(input.options).some((o) => o.value === value))
    ) {
      input.value = value;
    }
  }
  const response = await fetch(get("download").href);
  if (!response.ok) {
    throw Error(response.statusText);
  }
  const { suites } = await response.json();
  const data = suites.flatMap((suite) => {
    const pin = suite.reference;
    const upstream =
      pin?.repo && pin.revision
        ? `https://github.com/${pin.repo}/blob/${pin.revision}/`
        : "";
    const regressed = new Set(suite.comparison?.regressed);
    const recovered = new Set(suite.comparison?.recovered);
    return suite.results.map((row) => ({
      ...row,
      suite: suite.name,
      title: suite.title,
      change: regressed.has(row.id)
        ? "regressed"
        : recovered.has(row.id)
          ? "recovered"
          : "",
      source:
        upstream && /^(test|tests)\//.test(row.id)
          ? upstream + row.id.split("/").map(encodeURIComponent).join("/")
          : "",
      search: [row.id, row.detail, row.expected, row.observed, suite.title]
        .join(" ")
        .toLowerCase()
    }));
  });
  const size = 80;
  let start = 0;
  let selected = [];
  function display() {
    const rows = document.createDocumentFragment();
    const n = selected.length;
    const end = Math.min(start + size, n);
    const labels = { pass: "Passed", fail: "Failed", unresolved: "Unresolved" };
    for (const item of selected.slice(start, end)) {
      const row = document.createElement("tr");
      const cell = row.insertCell();
      if (item.source) {
        const link = document.createElement("a");
        link.href = item.source;
        link.textContent = item.id;
        cell.append(link);
      } else {
        cell.textContent = item.id;
      }
      const profile = document.createElement("small");
      profile.textContent = [item.title, item.change].filter(Boolean).join(" · ");
      cell.append(profile);
      const targets = row.insertCell();
      for (const [target, state] of Object.entries(item.backends)) {
        const badge = document.createElement("span");
        badge.className = `badge ${state === "unresolved" ? "in-progress" : state}`;
        badge.textContent = `${target} · ${labels[state]}`;
        targets.append(badge);
      }
      const result = row.insertCell();
      if (item.suite === "diagnostics" && item.detail.length >= 750) {
        const details = document.createElement("details");
        const label = document.createElement("summary");
        label.textContent = "Show all diagnostic codes and positions";
        const text = document.createElement("p");
        text.textContent = `Expected ${item.expected}\nObserved ${item.observed}`;
        details.append(label, text);
        result.append(details);
      } else {
        result.textContent = item.detail;
      }
      rows.append(row);
    }
    get("results").tBodies[0].replaceChildren(rows);
    get("results").parentElement.scrollTop = 0;
    get("count").textContent = n
      ? `${start + 1}–${end} of ${n.toLocaleString("en-US")} cases`
      : "No matching cases";
    get("prev").disabled = !start;
    get("next").disabled = end >= n;
    get("prev").hidden = get("next").hidden = n <= size;
  }
  function filter(event) {
    const suite = get("suite").value;
    const state = get("state").value;
    const target = get("target").value;
    const query = get("query").value.trim().toLowerCase();
    selected = data.filter((item) => {
      const status = target === "all" ? item.status : item.backends[target];
      return (
        status &&
        (suite === "all" || suite === item.suite) &&
        (state === "all" ||
          status === state ||
          item.change === state ||
          item.difference === state) &&
        item.search.includes(query)
      );
    });
    const report = suites.find((s) => s.name === suite);
    document.getElementById("profile-scope").textContent = report
      ? `${report.scope} Measured ${report.measured.slice(0, 10)} · checkout ${report.base.slice(0, 10)}.`
      : "";
    start = 0;
    display();
    if (event) {
      const address = new URL(location.href);
      for (const key of controls) {
        const value = get(key).value;
        if (value && (key === "query" || value !== "all")) {
          address.searchParams.set(key, value);
        } else {
          address.searchParams.delete(key);
        }
      }
      address.hash = "observations";
      history.replaceState(null, "", address);
    }
  }
  get("prev").addEventListener("click", () => {
    start -= size;
    display();
  });
  get("next").addEventListener("click", () => {
    start += size;
    display();
  });
  get("reset").addEventListener("click", (event) => {
    for (const key of controls) {
      get(key).value = key === "query" ? "" : "all";
    }
    filter(event);
  });
  for (const key of controls) {
    get(key).addEventListener("input", filter);
  }
  filter();
}

showObservations().catch(() => {
  document.getElementById("behavior-count").textContent =
    "Could not load observations. Reload the page to retry.";
});
