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
    title: "CUI surface rendering",
    intro: "Same widgets. Verified pixels."
  },
  mui: {
    key: "mui",
    title: "Material UI",
    intro: "Same TSX. Startup and interactions."
  },
  love: {
    key: "love",
    title: byId("suite").textContent,
    intro: byId("intro").textContent.trim()
  },
  "react-native": {
    key: "react",
    title: "Touch response",
    intro: "Same Android grid. Verified frames."
  },
  shovey: {
    key: "love",
    title: "Shovey · Full game",
    intro: "Startup, frames, memory and size."
  },
  wasm4: {
    key: "wasm4",
    title: "Cartridge graphics",
    intro: "Same C cartridge. Verified graphics."
  }
};
const comparisons = Array.from(byId("framework").options, (option) => option.value);
let request;
let selection;
const manifest = fetch("assets/benchmark-platforms.json", { cache: "no-cache" }).then(
  async (response) => {
    if (!response.ok) {
      throw new Error(`Platform index: HTTP ${response.status}`);
    }
    const data = await response.json();
    if (data.schema !== 1 || !data.suites || !data.platforms) {
      throw new Error("Invalid platform index");
    }
    return data;
  }
);
// Selection reports an index failure through the page's status region.
manifest.catch(() => {});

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

function statistics(values) {
  const mean = values.reduce((sum, value) => sum + value, 0) / values.length;
  return {
    n: values.length,
    median: median(values),
    mean,
    p95: p95(values),
    min: values.reduce((a, b) => Math.min(a, b), Infinity),
    max: values.reduce((a, b) => Math.max(a, b), -Infinity),
    sd: Math.sqrt(
      values.reduce((sum, value) => sum + (value - mean) ** 2, 0) / values.length
    )
  };
}

function statisticsTable(series, unit = "ms") {
  const wrap = element("div", "", "statistics-table");
  const table = element("table");
  const head = element("tr");
  for (const label of [
    "Runtime",
    "n",
    "Median",
    "Mean",
    "p95",
    "Min",
    "Max",
    "Std dev"
  ]) {
    const cell = element("th", label);
    cell.scope = "col";
    head.append(cell);
  }
  const thead = element("thead");
  thead.append(head);
  table.append(thead);
  const body = element("tbody");
  for (const [key, values] of Object.entries(series)) {
    if (!values.length) {
      continue;
    }
    const stats = statistics(values);
    const row = element("tr");
    const name = element("th", labels[key], key);
    name.scope = "row";
    row.append(name, element("td", String(stats.n)));
    for (const field of ["median", "mean", "p95", "min", "max", "sd"]) {
      row.append(element("td", metricValue(stats[field], unit)));
    }
    body.append(row);
  }
  table.append(body);
  wrap.append(table);
  return wrap;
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

function measurementDate(value) {
  return `Measured ${new Date(value).toLocaleString("en-GB", {
    day: "numeric",
    month: "short",
    year: "numeric",
    hour: "2-digit",
    minute: "2-digit",
    hourCycle: "h23",
    timeZone: "UTC"
  })} UTC`;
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
  const complete = ["zx", other].filter((key) =>
    row[key].every((batch) => !batch.error && Array.isArray(batch.ms))
  );
  if (complete.length) {
    breakdown.append(
      statisticsTable(
        Object.fromEntries(
          complete.map((key) => [key, row[key].flatMap((batch) => batch.ms)])
        )
      )
    );
    for (const key of complete) {
      breakdown.append(
        element(
          "p",
          `${labels[key]} · run medians ${row[key].map((batch) => displayTime(median(batch.ms))).join(" / ")}`
        )
      );
    }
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

function showScore(rows, other, tail, data) {
  byId("metric-title").textContent =
    `ZX / ${labels[other]} · ${tail ? "p95" : "median"} ratios`;
  byId("tie-label").textContent = tail ? "Equal p95 times" : "Equal medians";
  const valid = rows.filter(
    (row) => !row.problems && Number.isFinite(row.ratio) && row.ratio > 0
  );
  const ratios = valid.map((row) => row.ratio);
  const stat = (label, value) => {
    const item = element("div");
    item.append(element("dt", label), element("dd", value));
    return item;
  };
  byId("aggregate-stats").replaceChildren(
    stat("Median ratio", ratios.length ? `${median(ratios).toFixed(3)}×` : "—"),
    stat(
      "Geometric mean",
      ratios.length
        ? `${Math.exp(ratios.reduce((sum, value) => sum + Math.log(value), 0) / ratios.length).toFixed(3)}×`
        : "—"
    ),
    stat("Samples / runtime", String(valid.length * data.pairs * data.samples)),
    stat("Workloads", `${valid.length} / ${rows.length}`)
  );
  byId("summary").textContent =
    `Below 1× favors ZX · ${rows.filter((row) => row.problems).length} failed`;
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
  byId("run-date").textContent = measurementDate(data.measured);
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
  metric.value = url.searchParams.get("metric") === "p95" ? "p95" : "median";
  function measure() {
    const tail = metric.value === "p95";
    rows = workloads.map((row) => compare(row, data, other, tail ? p95 : median));
    showScore(rows, other, tail, data);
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

function metricValue(value, unit) {
  if (unit === "bytes") {
    return value >= 1048576
      ? `${(value / 1048576).toFixed(2)} MiB`
      : `${(value / 1024).toFixed(2)} KiB`;
  }
  if (unit === "percent") {
    return `${value.toFixed(2)}%`;
  }
  return displayTime(value);
}

function showApplication(data) {
  if (
    data.validation?.passed !== true ||
    data.application?.id !== "shovey" ||
    !Array.isArray(data.metrics) ||
    !data.metrics.length
  ) {
    throw new Error("Invalid application measurement");
  }
  byId("application-date").textContent = measurementDate(data.measured);
  byId("application-summary").textContent =
    data.description || "Same game, assets and scenarios.";
  const reference = data.participants?.love;
  if (reference?.status === "unavailable") {
    byId("application-summary").textContent = "ZX measured · .love unavailable";
  }
  byId("application-reference").textContent = reference?.error || "";
  for (const metric of data.metrics) {
    if (!["ms", "bytes", "percent"].includes(metric.unit)) {
      throw new Error("Unknown application metric unit");
    }
    const details = element("details");
    const summary = element("summary");
    const work = element("span", "", "work");
    work.append(
      element("span", metric.group || "Full application", "eyebrow"),
      element("strong", metric.name)
    );
    const times = element("span", "", "times");
    const verdict = element("span", "", "verdict");
    const breakdown = element("div", "", "breakdown");
    breakdown.append(element("p", metric.description));
    if (metric.samplesNote) {
      breakdown.append(element("p", metric.samplesNote, "muted"));
    }
    const keys = ["zx", "love"].filter(
      (key) =>
        Array.isArray(metric[key]) &&
        metric[key].length &&
        metric[key].every((value) => Number.isFinite(value) && value >= 0)
    );
    if (metric.error || !keys.length) {
      verdict.append(element("strong", "Not measured"));
      breakdown.append(element("p", metric.error || "No verified samples."));
    } else {
      const medians = Object.fromEntries(keys.map((key) => [key, median(metric[key])]));
      const scale = Math.max(...Object.values(medians));
      for (const key of keys) {
        const bar = element("span", "", `bar ${key}`);
        const track = element("i");
        track.setAttribute("aria-hidden", "true");
        const line = element("b");
        line.style.width = `${scale ? (100 * medians[key]) / scale : 0}%`;
        track.append(line);
        bar.append(
          element("span", labels[key]),
          track,
          element("span", metricValue(medians[key], metric.unit))
        );
        times.append(bar);
      }
      breakdown.append(
        statisticsTable(
          Object.fromEntries(keys.map((key) => [key, metric[key]])),
          metric.unit
        )
      );
      if (keys.length === 1) {
        verdict.append(element("strong", "Unpaired"));
      } else {
        const lower = metric.lowerIsBetter !== false;
        const winner =
          medians.zx === medians.love
            ? null
            : medians.zx < medians.love === lower
              ? "zx"
              : "love";
        if (!winner) {
          verdict.append(element("strong", "Equal medians"));
        } else {
          const loser = winner === "zx" ? "love" : "zx";
          const base = medians[loser];
          const difference = base
            ? `${((100 * Math.abs(medians[winner] - base)) / base).toFixed(1)}% ${lower ? "lower" : "higher"}`
            : "Higher";
          verdict.append(element("strong", `${labels[winner]} ${difference}`, winner));
        }
      }
    }
    summary.append(work, times, verdict);
    details.append(summary, breakdown);
    byId("application-metrics").append(details);
  }
  for (const [name, value] of Object.entries(data.host || {})) {
    byId("machine").append(
      element("dt", name),
      element("dd", typeof value === "object" ? JSON.stringify(value) : String(value))
    );
  }
  if (data.scenarios?.length) {
    byId("machine").append(
      element("dt", "Scenarios"),
      element(
        "dd",
        data.scenarios.map((scenario) => scenario.name || scenario.id).join(" · ")
      )
    );
  }
  byId("application-results").hidden = false;
  byId("status").hidden = true;
}

async function select(id, platform, kind, execution) {
  request?.abort();
  request = new AbortController();
  const { signal } = request;
  selection = `${kind}/${id}/${platform}/${execution}`;
  const { key, title, intro } = suites[id];
  byId("framework").value = id;
  byId("framework-label").hidden = kind === "applications";
  byId("benchmark-kind").value = kind;
  byId("platform").value = platform;
  byId("execution").value = execution;
  byId("execution-label").hidden = platform !== "windows";
  byId("application-label").hidden = kind !== "applications";
  for (const node of document.querySelectorAll("[data-suite]")) {
    node.hidden = node.dataset.suite !== id;
  }
  byId("comparison").dataset.comparison = id;
  byId("runtime-heading").hidden = kind === "applications";
  byId("app-heading").hidden = kind !== "applications";
  byId("suite").textContent = title;
  byId("intro").textContent = intro;
  byId("opponent").textContent = labels[key];
  byId("opponent").className = key;
  byId("other-faster").value = key;
  byId("other-faster").textContent = `${labels[key]} faster`;
  byId("raw").hidden = true;
  document.title = `Ziran · ${kind === "applications" ? "Shovey full game" : `.zx vs ${labels[key]}`} benchmarks`;
  for (const name of ["score", "results", "application-results"]) {
    byId(name).hidden = true;
  }
  byId("platform-note").textContent = "";
  byId("status").textContent = "Loading measurements…";
  byId("status").hidden = false;
  for (const name of ["machine", "rows", "bundles", "application-metrics"]) {
    byId(name).replaceChildren();
  }
  byId("group").length = 1;
  for (const name of ["group", "result", "order"]) {
    byId(name).selectedIndex = 0;
  }
  byId("love-command").textContent =
    `tests/benchmarks/love/run --platform ${platform}${platform === "android" ? " --serial DEVICE_ID" : ""}${execution === "wine" ? " --wine" : ""} --output /tmp/love-benchmarks-${platform}${execution === "wine" ? "-wine" : ""}.json`;
  byId("application-command").textContent =
    `tests/benchmarks/applications/run --app shovey --platform ${platform} --output /tmp/shovey-benchmarks-${platform}.json`;
  try {
    const index = await manifest;
    if (signal.aborted) {
      return;
    }
    const platformRecord = index.suites[id]?.platforms[platform];
    const record =
      execution === "wine" ? platformRecord?.compatibility?.wine : platformRecord;
    const platformTitle =
      execution === "wine" ? "Windows · Wine on Linux" : index.platforms[platform];
    byId("platform-note").textContent = platformTitle;
    if (!record || record.status !== "measured") {
      byId("status").textContent =
        `${record?.status === "unsupported" ? "Not supported" : "Not measured"} on ${platformTitle}.`;
      return;
    }
    const response = await fetch(record.report, { cache: "no-cache", signal });
    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }
    const data = await response.json();
    if (signal.aborted) {
      return;
    }
    if (
      data.platform &&
      (data.platform.id !== platform ||
        (platform === "windows"
          ? data.platform.execution !== execution
          : data.platform.execution === "wine"))
    ) {
      throw new Error("The report does not match this platform");
    }
    if (!data.measured || !Number.isFinite(Date.parse(data.measured))) {
      throw new Error("Measurement date is missing");
    }
    byId("raw").href = record.report;
    byId("raw").hidden = false;
    byId("platform-note").textContent =
      `${platformTitle}${data.platform?.execution === "browser" ? " · Browser execution" : ""} · ${data.device || data.platform?.device || data.cpu || data.host?.cpu || "See run details below"}`;
    if (kind === "applications") {
      showApplication(data);
    } else {
      show(data, key);
    }
  } catch (error) {
    if (!signal.aborted) {
      byId("status").textContent =
        `Could not display the saved measurements. ${error.message}`;
    }
  }
}

async function fromLocation() {
  const url = new URL(location.href);
  const kind =
    url.searchParams.get("kind") === "applications" ? "applications" : "workloads";
  const id =
    kind === "applications"
      ? "shovey"
      : comparisons.find((id) => id === url.searchParams.get("compare")) || "love";
  try {
    const index = await manifest;
    if (url.href !== location.href) {
      return;
    }
    const requested = url.searchParams.get("platform");
    if (requested && !Object.hasOwn(index.platforms, requested)) {
      throw new Error("Unknown benchmark platform");
    }
    const platform = requested || index.suites[id].defaultPlatform;
    const execution = url.searchParams.get("execution") || "native";
    if (
      !["native", "wine"].includes(execution) ||
      (execution === "wine" && platform !== "windows")
    ) {
      throw new Error("Wine results require the Windows platform");
    }
    if (selection !== `${kind}/${id}/${platform}/${execution}`) {
      select(id, platform, kind, execution);
    }
  } catch (error) {
    byId("status").hidden = false;
    byId("status").textContent = `Could not load benchmark selection. ${error.message}`;
  }
}

function navigate(change) {
  const url = new URL(location.href);
  change(url.searchParams);
  url.hash = "";
  history.pushState(null, "", url);
  fromLocation();
}

byId("platform").onchange = () =>
  navigate((params) => {
    params.set("platform", byId("platform").value);
    params.delete("execution");
  });
byId("execution").onchange = () =>
  navigate((params) => params.set("execution", byId("execution").value));
byId("benchmark-kind").onchange = () =>
  navigate((params) => {
    params.set("kind", byId("benchmark-kind").value);
    params.set(
      "compare",
      byId("benchmark-kind").value === "applications" ? "shovey" : "love"
    );
    params.delete("metric");
  });
byId("application").onchange = () =>
  navigate((params) => params.set("compare", byId("application").value));

byId("framework").onchange = () =>
  navigate((params) => {
    params.set("compare", byId("framework").value);
    params.delete("metric");
  });
document.querySelector('a[href="#method"]').onclick = () => {
  byId("method").open = true;
};
window.addEventListener("popstate", fromLocation);
fromLocation();
