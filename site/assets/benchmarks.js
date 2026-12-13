"use strict";

const byId = (id) => document.getElementById(id);
const labels = {
  zx: ".zx",
  love: ".love",
  react: "React Native",
  wasm4: "WASM-4",
  cui: "Native CUI",
  mui: "React MUI"
};
const suites = {
  cui: {
    key: "cui",
    title: "Linux · CUI surface rendering",
    intro:
      "How fast can Ziran and native C redraw the same CUI widgets? Each sample covers eight frames, from button presses to charts with 256 points. Both apps must draw identical pixels."
  },
  mui: {
    key: "mui",
    title: "Browser · Material UI",
    intro:
      "How quickly does the same TSX respond in React and Ziran? Compare the live Material UI showcase and five apps, from a single keystroke to a list with 480 rows."
  },
  love: {
    key: "love",
    title: byId("suite").textContent,
    intro: byId("intro").textContent.trim()
  },
  "react-native": {
    key: "react",
    title: "Android · Touch response",
    intro:
      "How long does a tap take to change a grid? Two Android apps share the same TypeScript logic, from a single cell to the whole board."
  },
  wasm4: {
    key: "wasm4",
    title: "Browser · Cartridge graphics",
    intro:
      "One C cartridge, two browser runtimes. Compare lines, shapes, sprites and text drawn into the same four-color grid."
  }
};
const tabs = Array.from(document.querySelectorAll('[role="tab"]'));
let request;

function element(tag, text, className) {
  const node = document.createElement(tag);
  if (text) {
    node.textContent = text;
  }
  if (className) {
    node.className = className;
  }
  return node;
}

function median(values) {
  const sorted = [...values].sort((a, b) => a - b);
  const middle = Math.floor(sorted.length / 2);
  return sorted.length % 2 ? sorted[middle] : (sorted[middle - 1] + sorted[middle]) / 2;
}

function p95(values) {
  const sorted = [...values].sort((a, b) => a - b);
  return sorted[Math.ceil(0.95 * sorted.length) - 1];
}

function compare(row, data, other, statistic) {
  const times = {};
  const problems = [];
  for (const platform of ["zx", other]) {
    const batches = row[platform];
    if (batches.length !== data.pairs) {
      throw new Error("Missing pairs");
    }
    const samples = [];
    for (const batch of batches) {
      if (batch.error) {
        problems.push(`${labels[platform]} — ${batch.error}`);
      } else if (
        batch.ms.length === data.samples &&
        batch.ms.every((t) => Number.isFinite(t) && t > 0)
      ) {
        samples.push(...batch.ms);
      } else {
        throw new Error("Invalid timing samples");
      }
    }
    if (samples.length === data.pairs * data.samples) {
      times[platform] = statistic(samples);
    }
  }
  if (problems.length) {
    return { ...row, times, problems: [...new Set(problems)], result: "error" };
  }
  const ratio = times.zx / times[other];
  const result = ratio < 1 ? "zx" : ratio > 1 ? other : "tie";
  const leads = row.zx.map((batch, i) =>
    Math.sign(median(batch.ms) - median(row[other][i].ms))
  );
  return {
    ...row,
    times,
    result,
    ratio,
    mixed: leads.includes(-1) && leads.includes(1)
  };
}

function displayTime(value) {
  return value === undefined ? "Failed" : `${value.toFixed(value < 1 ? 4 : 3)} ms`;
}

function workload(row, other, tail) {
  const details = element("details");
  const summary = element("summary");
  const work = element("span", "", "work");
  work.append(
    element("span", row.group, "eyebrow"),
    element("strong", row.name),
    element("small", row.work)
  );
  const times = element("span", "", "times");
  for (const platform of ["zx", other]) {
    const bar = element("span", "", `bar ${platform}`);
    const track = element("i");
    track.setAttribute("aria-hidden", "true");
    if (!row.problems) {
      const line = element("b");
      line.style.width = `${(100 * row.times[platform]) / Math.max(row.times.zx, row.times[other])}%`;
      track.append(line);
    }
    bar.append(
      element("span", `${labels[platform]}`),
      track,
      element("span", displayTime(row.times[platform]))
    );
    times.append(bar);
  }
  const verdict = element("span", "", "verdict");
  if (row.problems) {
    verdict.append(
      element("strong", "Check failed"),
      element("small", "No comparison")
    );
  } else if (row.result === "tie") {
    verdict.append(element("strong", tail ? "Equal p95 times" : "Equal medians"));
  } else {
    const factor = Math.max(row.ratio, 1 / row.ratio);
    const difference = factor < 1.005 ? "<0.5% faster" : `${factor.toFixed(2)}× faster`;
    verdict.append(
      element("strong", `${labels[row.result]} ${difference}`, row.result)
    );
  }
  if (row.mixed) {
    verdict.append(element("small", "Median lead changed across runs"));
  }
  summary.append(work, times, verdict);
  const breakdown = element("div", "", "breakdown");
  for (const message of row.problems || []) {
    breakdown.append(element("p", message));
  }
  for (const platform of ["zx", other]) {
    const medians = row[platform].map((batch) =>
      batch.error ? "Failed" : displayTime(median(batch.ms))
    );
    const line = element("p");
    line.append(
      element("strong", `${labels[platform]} run medians`, platform),
      ` · ${medians.join(" · ")}`
    );
    if ((other === "mui" || other === "cui") && !row.problems) {
      const values = row[platform].flatMap((batch) => batch.ms);
      line.append(
        element(
          "strong",
          ` · median ${displayTime(median(values))} · p95 ${displayTime(p95(values))}`
        )
      );
    }
    breakdown.append(line);
  }
  details.append(summary, breakdown);
  return details;
}

function showBundles(bundles) {
  const size = (bytes) => `${(bytes / 1024).toFixed(1)} KiB`;
  for (const bundle of bundles) {
    const row = element("tr");
    const app = element("th", bundle.app);
    app.scope = "row";
    row.append(app);
    for (const platform of ["zx", "mui"]) {
      const sum = (field) =>
        bundle[platform].reduce((total, file) => total + file[field], 0);
      const cell = element("td", size(sum("bytes")));
      cell.append(element("small", `${size(sum("gzip"))} gzip`));
      row.append(cell);
    }
    byId("bundles").append(row);
  }
}

function showScore(rows, other, tail) {
  byId("metric-title").textContent = tail ? "Lower p95 time" : "Lower median time";
  byId("tie-label").textContent = tail ? "Equal p95 times" : "Equal medians";
  byId("strip").replaceChildren();
  const count = (result) => rows.filter((row) => row.result === result).length;
  for (const platform of ["zx", other]) {
    byId(platform === "zx" ? "zx-total" : "other-total").textContent =
      `${labels[platform]} ${count(platform)}`;
  }
  for (const result of ["zx", "tie", "error", other]) {
    for (let i = 0; i < count(result); i++) {
      byId("strip").append(element("span", "", result));
    }
  }
  const mixed = rows.filter((row) => row.mixed).length;
  byId("summary").textContent =
    `${rows.length} workloads · ${count("error")} failed · ${count("tie")} tied · ${mixed} changed median lead between runs`;
  if (other === "mui") {
    const startup = rows.filter((row) => row.group === "Startup");
    const interactions = rows.filter((row) => row.group !== "Startup");
    const faster = (group) => group.filter((row) => row.result === "zx").length;
    byId("summary").append(
      element(
        "span",
        `.zx led on ${faster(startup)} of ${startup.length} cold starts and ${faster(interactions)} of ${interactions.length} interactions.`,
        "split"
      )
    );
  }
}

function show(data, other) {
  if (
    !data.workloads.length ||
    data.pairs !== 4 ||
    data.samples !== 5 ||
    data.warmups !== 2
  ) {
    throw new Error("Unexpected benchmark design");
  }
  const workloads = [...data.workloads];
  if (other === "mui") {
    showBundles(data.bundles);
    workloads.sort(
      (a, b) => Number(b.group === "Startup") - Number(a.group === "Startup")
    );
  }
  byId("run-date").textContent = `Measured ${new Date(data.measured).toUTCString()}`;
  const revision = (repo) =>
    `${repo.base.slice(0, 12)}${repo.modified ? " + local changes" : ""}`;
  const machine =
    other === "mui"
      ? [
          ["Host", `${data.cpu} · ${data.system}`],
          [
            "Browser",
            `Chromium ${data.chromium} · ${data.viewport.width} × ${data.viewport.height}`
          ],
          [
            "React MUI",
            `React ${data.runtimes.react} · React DOM ${data.runtimes.reactDOM} · Material UI ${data.runtimes.material} · Emotion ${data.runtimes.emotion}`
          ],
          ["Build", `esbuild ${data.runtimes.esbuild} · Node ${data.runtimes.node}`],
          ["Ziran", `${revision(data.ziran)} · Material UI ${revision(data.module)}`]
        ]
      : other === "react"
        ? [
            ["Phone", `${data.device} · ${data.system} · ${data.abi}`],
            [
              "React Native",
              `${data.runtimes["react-native"]} · React ${data.runtimes.react} · Hermes ${data.runtimes["hermes-compiler"]}`
            ],
            ["Ziran", revision(data.ziran)],
            ["Grid SHA-256", data.sha256["grid.ts"]]
          ]
        : other === "wasm4"
          ? [
              ["Host", `${data.cpu} · ${data.system}`],
              ["Browser", `Chromium ${data.chromium}`],
              ["WASM-4", `${data.wasm4} · WebAssembly`],
              [
                "Ziran",
                `${revision(data.ziran)} · WASM-4 module ${revision(data.module)}`
              ],
              ["C SHA-256", data.sha256["cart.c"]]
            ]
          : other === "cui"
            ? [
                ["Host", `${data.cpu} · ${data.system}`],
                [
                  "Renderer",
                  `${data.renderer} · ${data.viewport.width} × ${data.viewport.height}`
                ],
                ["Native CUI", `Upstream ${data.upstream.slice(0, 12)} · ${data.cc}`],
                [
                  "Ziran",
                  `${revision(data.ziran)} · CUI module ${revision(data.module)}`
                ],
                ["ZX SHA-256", data.sha256["scenes.zx"]]
              ]
            : [
                ["Host", `${data.cpu} · ${data.system}`],
                [
                  "Stock LÖVE",
                  `${data.runtimes[other].version.slice(0, 3).join(".")} · ${data.runtimes[other].engine[0]} · ${data.runtimes[other].renderer.slice(0, 2).join(" ")}`
                ],
                [
                  "Ziran",
                  `${revision(data.ziran)} · LÖVE module ${revision(data.module)} · ${data.runtimes.zx.renderer[1]}`
                ],
                ["Renderer", data.runtimes.zx.renderer[3]],
                ["Save volume", `${data.filesystem} · no explicit disk sync`],
                ["Lua SHA-256", data.sha256["main.lua"]]
              ];
  for (const [label, value] of machine) {
    byId("machine").append(element("dt", label), element("dd", value));
  }

  for (const group of new Set(workloads.map((row) => row.group))) {
    byId("group").add(new Option(group, group));
  }
  let rows;
  const metric = byId("metric");
  const url = new URL(location.href);
  metric.value =
    other === "mui" && url.searchParams.get("metric") === "p95" ? "p95" : "median";
  function measure() {
    const tail = metric.value === "p95";
    rows = workloads.map((row) => compare(row, data, other, tail ? p95 : median));
    showScore(rows, other, tail);
    filter();
  }
  metric.onchange = () => {
    const locationURL = new URL(location.href);
    if (metric.value === "p95") {
      locationURL.searchParams.set("metric", "p95");
    } else {
      locationURL.searchParams.delete("metric");
    }
    history.replaceState(null, "", locationURL);
    measure();
  };
  function filter() {
    const group = byId("group").value;
    const result = byId("result").value;
    const order = byId("order").value;
    const selected = rows.filter(
      (row) =>
        (group === "all" || row.group === group) &&
        (result === "all" || result === row.result || (result === "mixed" && row.mixed))
    );
    if (order !== "group") {
      selected.sort((a, b) => {
        if (a.problems || b.problems) {
          return Number(!!a.problems) - Number(!!b.problems);
        }
        return order === "gap" ? b.ratio - a.ratio : a.ratio - b.ratio;
      });
    }
    byId("rows").replaceChildren(
      ...selected.map((row) => workload(row, other, metric.value === "p95"))
    );
    byId("count").textContent = selected.length
      ? `${selected.length} of ${rows.length} workloads`
      : "No matching workloads";
  }
  for (const id of ["group", "result", "order"]) {
    byId(id).onchange = filter;
  }
  measure();
  byId("score").hidden = false;
  byId("results").hidden = false;
  byId("status").hidden = true;
}

async function select(tab) {
  request?.abort();
  request = new AbortController();
  const { signal } = request;
  const { key, title, intro } = suites[tab.id];
  for (const node of tabs) {
    node.setAttribute("aria-selected", String(node === tab));
    node.tabIndex = node === tab ? 0 : -1;
  }
  for (const node of document.querySelectorAll("[data-suite]")) {
    node.hidden = node.dataset.suite !== tab.id;
  }
  byId("comparison").setAttribute("aria-labelledby", tab.id);
  byId("suite").textContent = title;
  byId("intro").textContent = intro;
  byId("opponent").textContent = labels[key];
  byId("opponent").className = key;
  byId("other-total").className = key;
  byId("other-faster").value = key;
  byId("other-faster").textContent = `${labels[key]} faster`;
  byId("raw").href = `assets/${tab.id}-benchmarks.json`;
  document.title = `Ziran · .zx vs ${labels[key]} benchmarks`;
  byId("score").hidden = true;
  byId("results").hidden = true;
  byId("status").textContent = "Loading measurements…";
  byId("status").hidden = false;
  for (const id of ["machine", "rows", "strip", "bundles"]) {
    byId(id).replaceChildren();
  }
  byId("group").length = 1;
  for (const id of ["group", "result", "order"]) {
    byId(id).selectedIndex = 0;
  }
  try {
    const response = await fetch(byId("raw").href, { cache: "no-cache", signal });
    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }
    const data = await response.json();
    if (!signal.aborted) {
      show(data, key);
    }
  } catch (error) {
    if (!signal.aborted) {
      byId("status").textContent =
        `Could not display the saved measurements. ${error.message}`;
    }
  }
}

function fromLocation() {
  const name = new URL(location.href).searchParams.get("compare");
  const tab = tabs.find((node) => node.id === name) ?? tabs[0];
  if (!request || tab.getAttribute("aria-selected") !== "true") {
    select(tab);
  }
}

for (const [index, tab] of tabs.entries()) {
  tab.addEventListener("click", () => {
    if (tab.getAttribute("aria-selected") === "true") {
      return;
    }
    const url = new URL(location.href);
    url.hash = "";
    url.searchParams.set("compare", tab.id);
    url.searchParams.delete("metric");
    history.pushState(null, "", url);
    select(tab);
  });
  tab.addEventListener("keydown", (event) => {
    const next = {
      ArrowRight: (index + 1) % tabs.length,
      ArrowLeft: (index + tabs.length - 1) % tabs.length,
      Home: 0,
      End: tabs.length - 1
    }[event.key];
    if (next === undefined) {
      return;
    }
    event.preventDefault();
    tabs[next].focus();
    tabs[next].click();
  });
}
window.addEventListener("popstate", fromLocation);
document.querySelector(".comparisons").hidden = false;
fromLocation();
