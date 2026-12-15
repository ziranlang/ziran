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
    intro: "Classic 1 · Startup, gameplay and memory"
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

function svgNode(tag, attributes = {}, text) {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [name, value] of Object.entries(attributes)) {
    node.setAttribute(name, String(value));
  }
  if (text !== undefined) {
    node.textContent = text;
  }
  return node;
}

function sampleDetails(series, unit = "ms") {
  const entries = Object.entries(series).filter(([, values]) => values.length);
  const figure = element("figure", "", "sample-chart");
  const maximum = Math.max(...entries.flatMap(([, values]) => values)) || 1;
  const axis = entries.length * 55 + 10;
  const svg = svgNode("svg", {
    viewBox: `0 0 420 ${axis + 28}`,
    role: "img",
    "aria-label": "Raw samples, range, median, mean, p95 and standard deviation"
  });
  const x = (value) => 88 + (320 * value) / maximum;
  entries.forEach(([key, values], index) => {
    const s = statistics(values);
    const y = 28 + index * 55;
    const group = svgNode("g", { class: key });
    group.append(svgNode("text", { x: 0, y: y + 4 }, labels[key]));
    group.append(
      svgNode("text", { x: 0, y: y + 20, class: "sample-count" }, `n = ${s.n}`)
    );
    const band = svgNode("rect", {
      x: x(Math.max(0, s.mean - s.sd)),
      y: y - 9,
      width: x(Math.min(maximum, s.mean + s.sd)) - x(Math.max(0, s.mean - s.sd)),
      height: 18,
      fill: "currentColor",
      opacity: 0.12
    });
    band.append(
      svgNode(
        "title",
        {},
        `Mean ± population SD: ${metricValue(s.sd, unit)}; band clipped at axis bounds`
      )
    );
    group.append(
      band,
      svgNode("line", {
        x1: x(s.min),
        x2: x(s.max),
        y1: y,
        y2: y,
        stroke: "currentColor",
        "stroke-width": 2
      })
    );
    values.forEach((value, i) => {
      const dot = svgNode("circle", {
        cx: x(value),
        cy: y + ((i % 5) - 2) * 2.5,
        r: 2.5,
        fill: "currentColor",
        opacity: 0.4
      });
      dot.append(
        svgNode(
          "title",
          {},
          `${labels[key]} sample ${i + 1}: ${metricValue(value, unit)}`
        )
      );
      group.append(dot);
    });
    const middle = svgNode("line", {
      x1: x(s.median),
      x2: x(s.median),
      y1: y - 12,
      y2: y + 12,
      stroke: "currentColor",
      "stroke-width": 3
    });
    middle.append(svgNode("title", {}, `Median: ${metricValue(s.median, unit)}`));
    const mean = svgNode("circle", {
      cx: x(s.mean),
      cy: y,
      r: 5,
      fill: "var(--panel)",
      stroke: "currentColor",
      "stroke-width": 2
    });
    mean.append(svgNode("title", {}, `Mean: ${metricValue(s.mean, unit)}`));
    const p = x(s.p95);
    const tail = svgNode("path", {
      d: `M ${p} ${y - 6} l 6 6 l -6 6 l -6 -6 Z`,
      fill: "currentColor"
    });
    tail.append(svgNode("title", {}, `p95: ${metricValue(s.p95, unit)}`));
    group.append(middle, mean, tail);
    svg.append(group);
  });
  svg.append(
    svgNode("line", { x1: 88, x2: 408, y1: axis, y2: axis, class: "chart-axis" })
  );
  for (const [i, value] of [0, maximum / 2, maximum].entries()) {
    svg.append(
      svgNode(
        "text",
        {
          x: x(value),
          y: axis + 20,
          class: "chart-tick",
          "text-anchor": i === 0 ? "start" : i === 2 ? "end" : "middle"
        },
        metricValue(value, unit)
      )
    );
  }
  figure.append(
    svg,
    element("figcaption", "│ Median · ○ Mean · ◆ p95 · shaded ± SD", "chart-legend")
  );
  const numbers = element("details", "", "sample-numbers");
  numbers.append(element("summary", "Numbers"), statisticsTable(series, unit));
  const fragment = document.createDocumentFragment();
  fragment.append(figure, numbers);
  return fragment;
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
    verdict.append(element("strong", `ZX matches ${labels[other]}`));
  } else {
    const factor = Math.max(row.ratio, 1 / row.ratio);
    const difference = factor < 1.005 ? "<0.5%" : `${factor.toFixed(2)}×`;
    verdict.append(
      element(
        "strong",
        `ZX ${difference} ${row.ratio < 1 ? "faster" : "slower"} than ${labels[other]}`,
        row.result
      )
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
      sampleDetails(
        Object.fromEntries(
          complete.map((key) => [key, row[key].flatMap((batch) => batch.ms)])
        )
      )
    );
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
    `ZX vs ${labels[other]} · ${tail ? "p95" : "median"}`;
  byId("tie-label").textContent = tail ? "Equal p95 times" : "Equal medians";
  const valid = rows.filter(
    (row) => !row.problems && Number.isFinite(row.ratio) && row.ratio > 0
  );
  const ratios = valid.map((row) => row.ratio);
  const charts = byId("aggregate-charts");
  charts.replaceChildren();
  for (const [name, ratio] of [
    ["Median", ratios.length ? median(ratios) : null],
    [
      "Geometric mean",
      ratios.length
        ? Math.exp(
            ratios.reduce((sum, value) => sum + Math.log(value), 0) / ratios.length
          )
        : null
    ]
  ]) {
    const figure = element("figure", "", "comparison-chart");
    figure.dataset.statistic = name;
    figure.dataset.ratio = ratio === null ? "" : String(ratio);
    figure.append(element("figcaption", name));
    if (ratio === null) {
      figure.append(element("strong", "No paired results"));
    } else {
      const factor = Math.max(ratio, 1 / ratio);
      const direction = ratio < 1 ? "faster" : "slower";
      const difference = factor < 1.005 ? "<0.5%" : `${factor.toFixed(2)}×`;
      const verdict =
        ratio === 1
          ? `ZX matches ${labels[other]}`
          : `ZX ${difference} ${direction} than ${labels[other]}`;
      figure.append(element("strong", verdict, ratio <= 1 ? "zx" : other));
      for (const [key, value] of [
        ["zx", ratio],
        [other, 1]
      ]) {
        const bar = element("span", "", `bar ${key}`);
        const track = element("i");
        track.setAttribute("aria-hidden", "true");
        const line = element("b");
        line.style.width = `${(100 * value) / Math.max(1, ratio)}%`;
        track.append(line);
        bar.append(
          element("span", key === "zx" ? "ZX" : labels[key]),
          track,
          element("span", `${value.toFixed(3)}×`)
        );
        figure.append(bar);
      }
    }
    charts.append(figure);
  }
  const samples = element("figure", "", "samples-chart");
  samples.append(element("figcaption", "Paired samples"));
  for (const key of ["zx", other]) {
    const bar = element("span", "", `bar ${key}`);
    const track = element("i");
    const line = element("b");
    line.style.width = valid.length ? "100%" : "0%";
    track.setAttribute("aria-hidden", "true");
    track.append(line);
    bar.append(
      element("span", labels[key]),
      track,
      element("span", String(valid.length * data.pairs * data.samples))
    );
    samples.append(bar);
  }
  const checks = element("figure", "", "checks-chart");
  checks.append(element("figcaption", "Validated"));
  const svg = svgNode("svg", {
    viewBox: "0 0 100 100",
    role: "img",
    "aria-label": `${valid.length} of ${rows.length} workloads passed; ${rows.length - valid.length} failed`
  });
  svg.append(svgNode("circle", { cx: 50, cy: 50, r: 39, class: "check-track" }));
  svg.append(
    svgNode("circle", {
      cx: 50,
      cy: 50,
      r: 39,
      pathLength: 100,
      "stroke-dasharray": `${(100 * valid.length) / rows.length} 100`,
      class: "check-pass"
    })
  );
  svg.append(
    svgNode(
      "text",
      { x: 50, y: 54, "text-anchor": "middle" },
      `${valid.length}/${rows.length}`
    )
  );
  checks.append(svg, element("span", `${rows.length - valid.length} failed`, "muted"));
  charts.append(samples, checks);
  const distribution = byId("ratio-distribution");
  distribution.replaceChildren(
    element("figcaption", "Workloads · log scale · ← ZX faster")
  );
  if (valid.length) {
    const low = Math.min(-1, Math.floor(Math.log2(Math.min(...ratios))));
    const high = Math.max(1, Math.ceil(Math.log2(Math.max(...ratios))));
    const x = (value) => 24 + (372 * (Math.log2(value) - low)) / (high - low);
    const plot = svgNode("svg", {
      viewBox: "0 0 420 76",
      role: "img",
      "aria-label": `${valid.length} workload time ratios on a logarithmic scale`
    });
    plot.append(
      svgNode("line", { x1: 24, x2: 396, y1: 31, y2: 31, class: "chart-axis" })
    );
    plot.append(
      svgNode("line", { x1: x(1), x2: x(1), y1: 8, y2: 48, class: "chart-baseline" })
    );
    valid.forEach((row, i) => {
      const dot = svgNode("circle", {
        cx: x(row.ratio),
        cy: 31 + ((i % 5) - 2) * 5,
        r: 3.5,
        class: row.result,
        fill: "currentColor",
        "data-ratio": row.ratio
      });
      dot.append(
        svgNode(
          "title",
          {},
          `${row.name}: ZX ${Math.max(row.ratio, 1 / row.ratio).toFixed(2)}× ${row.ratio < 1 ? "faster" : row.ratio > 1 ? "slower" : "equal"} vs ${labels[other]}`
        )
      );
      plot.append(dot);
    });
    for (const value of [2 ** low, 1, 2 ** high]) {
      plot.append(
        svgNode(
          "text",
          {
            x: x(value),
            y: 68,
            "text-anchor":
              value === 2 ** low ? "start" : value === 2 ** high ? "end" : "middle",
            class: "chart-tick"
          },
          `${value < 1 ? Number(value.toPrecision(2)) : value}×`
        )
      );
    }
    distribution.append(plot);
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

// Never reuse another build’s reference. Compute the verdict in the harness’s
// integer microseconds before rounding anything for display.
function moveWrites(run) {
  if (
    run.moves_ms?.length !== run.game.moves ||
    !run.moves_ms.every((move) => Number.isFinite(move.write) && move.write >= 0)
  ) {
    throw new Error("Invalid Shovey move write timings");
  }
  const ms = run.moves_ms.reduce((sum, move) => sum + move.write, 0);
  if (ms >= run.seconds * 1000 || ms > run.solve_ms) {
    throw new Error("Impossible Shovey move write total");
  }
  return ms;
}

function gameScore(data, aot) {
  const checks = data.validation?.checks;
  const runs = data.scenarios?.[0]?.runs;
  const metric = data.metrics?.find((item) => item.id === "process_ms");
  const profile = data.participants?.zx?.execution;
  const score = data.performance;
  const artifacts = data.artifacts?.zx;
  if (
    data.schema !== 1 ||
    data.application?.id !== "shovey" ||
    data.platform?.id !== "linux" ||
    data.validation?.passed !== true ||
    data.validation.referenceAvailable !== true ||
    data.validation.comparisonComputed !== true ||
    checks?.runs_total !== 14 ||
    checks.runs_passed !== 14 ||
    checks.deterministic_across_runs !== true ||
    data.scenarios.length !== 1 ||
    data.scenarios[0].id !== "classic-level-1" ||
    metric?.unit !== "ms" ||
    metric.lowerIsBetter !== true ||
    !Number.isFinite(Date.parse(data.measured)) ||
    !checks.end_state?.checkpoint_sha256 ||
    (aot
      ? score?.configuration !== "zx03-aot" ||
        artifacts?.bench_image?.format !== "ZX03" ||
        !artifacts.aot?.bench_sha256 ||
        profile?.tier !== "compiled" ||
        !(profile.compiled > 0) ||
        profile.interpreted !== 0
      : !data.participants?.zx?.label?.includes("ZX02") || artifacts?.aot)
  ) {
    throw new Error("Unverified Shovey build or execution tier");
  }
  const times = {};
  const excludingWrites = {};
  for (const side of ["zx", "love"]) {
    if (runs?.[side]?.length !== 7 || metric[side]?.length !== 7) {
      throw new Error("Incomplete Shovey pairs");
    }
    times[side] = median(
      runs[side].map((run, i) => {
        const us = Math.round(run.seconds * 1e6);
        if (
          run.run !== i + 1 ||
          run.position !== ((side === "zx") === (i % 2 === 0) ? 1 : 2) ||
          run.exit_code !== 0 ||
          run.timed_out !== false ||
          run.validation?.passed !== true ||
          !run.validation.checks?.length ||
          !run.validation.checks.every((c) => c.ok === true) ||
          JSON.stringify(run.game) !== JSON.stringify(checks.end_state) ||
          (side === "love" && !run.lua_jit?.startsWith("LuaJIT ")) ||
          !Number.isSafeInteger(us) ||
          us <= 0 ||
          us / 1000 !== metric[side][i]
        ) {
          throw new Error("Invalid Shovey timing or game state");
        }
        return us;
      })
    );
    excludingWrites[side] = median(
      runs[side].map((run) => run.seconds * 1000 - moveWrites(run))
    );
  }
  const met = 2 * times.zx <= times.love;
  if (
    score &&
    (score.pairs !== 7 ||
      score.target !== 2 ||
      score.median_us?.zx !== times.zx ||
      score.median_us?.love !== times.love ||
      score.verdict !== (met ? "met" : "missed"))
  ) {
    throw new Error("Inconsistent Shovey score");
  }
  return {
    ...times,
    met,
    ratio: times.love / times.zx,
    excludingWrites: excludingWrites.love / excludingWrites.zx
  };
}

function showBuilds(reports, selected) {
  const choices = byId("build-choices");
  choices.replaceChildren();
  for (const index of [1, 0]) {
    const report = reports[index];
    const title = index ? "ZX03 AOT · Experimental" : "ZX02 · Earlier run";
    if (report.status === "rejected") {
      choices.append(element("p", `${title} · ${report.reason.message}`, "muted"));
      continue;
    }
    const { data, score } = report.value;
    const url = new URL(location.href);
    url.searchParams.set("tier", index ? "zx03-aot" : "zx02");
    const link = element("a");
    link.href = url.href;
    link.append(
      element("strong", title),
      element(
        "small",
        `${(score.zx / 1000).toFixed(1)} ms vs LÖVE ${(score.love / 1000).toFixed(1)} ms`
      ),
      element("b", `${score.ratio.toFixed(3)}×`),
      element("small", `${score.excludingWrites.toFixed(3)}× excluding move writes`)
    );
    choices.append(link);
    if (index !== selected) {
      continue;
    }
    link.setAttribute("aria-current", "page");
    const label = index ? "ZX03 AOT" : "ZX02";
    const revision = data.participants.zx.revisions.ziran;
    const budget = score.love / 2000;
    byId("build-verdict").textContent =
      `${label} was ${Math.abs(score.zx / 1000 - budget).toFixed(1)} ms ${score.met ? "under" : "over"} the 2× wall-time limit of ${budget.toFixed(1)} ms. LÖVE syncs each save to disk on Linux. Ziran syncs the save folder when the game requests a flush. Disk latency affects the overall ratio.`;
    byId("build-source").textContent =
      `${measurementDate(data.measured)} · Shovey ${data.application.version} · ${revision.commit.slice(0, 8)}${revision.dirty ? " with local changes" : ""}`;
    byId("game-breakdown").textContent = `Where time goes · ${label}`;
    byId("application-title").textContent = `${label} application metrics`;
  }
  byId("game-builds").hidden = false;
}

function showGameProfile(data) {
  const runs = data.scenarios[0].runs;
  const pairs = runs.zx.length;
  const game = data.validation.checks.end_state;
  const engines = ["zx", "love"];
  if (
    !pairs ||
    !engines.every(
      (key) =>
        runs[key].length === pairs &&
        runs[key].every(
          (run) =>
            run.validation.passed &&
            run.game.checkpoint_sha256 === game.checkpoint_sha256
        )
    )
  ) {
    throw new Error("Incomplete Shovey run pairs");
  }
  const metrics = new Map(data.metrics.map((metric) => [metric.id, metric]));
  for (const metric of metrics.values()) {
    const count = metric.group === "size" ? 1 : pairs;
    if (
      metric.error ||
      !engines.every(
        (key) =>
          metric[key]?.length === count &&
          metric[key].every((value) => Number.isFinite(value) && value >= 0)
      )
    ) {
      throw new Error(`Missing verified measurements for ${metric.name}`);
    }
  }
  const times = byId("game-times");
  const totals = byId("game-totals");
  times.replaceChildren();
  totals.replaceChildren();
  const perRun = (key, select) => median(runs[key].map(select));
  const json = (key) =>
    perRun(key, (run) => run.startup.parts_ms.json + run.startup.parts_ms.atlasJson);
  const value = (id, key) => median(metrics.get(id)[key]);
  function addRow(body, name, measure) {
    const row = element("tr");
    const heading = element("th", name);
    heading.scope = "row";
    row.append(heading);
    for (const key of engines) {
      const ms = typeof measure === "function" ? measure(key) : value(measure, key);
      row.append(element("td", `${ms.toFixed(ms >= 100 ? 1 : 2)} ms`, key));
    }
    body.append(row);
  }
  addRow(times, "Launch to exit", "process_ms");
  addRow(times, "Total minus move writes", (key) =>
    perRun(key, (run) => run.seconds * 1000 - moveWrites(run))
  );
  addRow(times, "CPU time", "cpu_ms");
  addRow(times, "First draw", "startup_first_draw_completed_ms");
  addRow(times, "Startup JSON", json);
  addRow(times, "Frame interval · p95", "frame_interval_p95_ms");
  addRow(times, "Outside the solve", (key) =>
    perRun(key, (run) => run.seconds * 1000 - run.solve_ms)
  );
  addRow(times, "Level solve", "solve_ms");
  addRow(times, "Solve minus file writes", (key) =>
    perRun(key, (run) => run.solve_ms - moveWrites(run))
  );
  addRow(times, "Move frame", "move_frame_ms");
  const sumMoves = (measure) => (key) =>
    perRun(key, (run) =>
      run.moves_ms.reduce((sum, move) => sum + measure(move, run), 0)
    );
  const label = element("th", `All ${game.moves} moves`);
  label.scope = "rowgroup";
  label.colSpan = 3;
  totals.insertRow().append(label);
  const stages = [
    ["Save encoding", sumMoves((move) => move.encode)],
    ["File writes", sumMoves((move) => move.write)],
    ["Move handling", sumMoves((move) => move.total - move.encode - move.write)],
    ["Drawing", sumMoves((move, run) => run.frames.draws_ms[move.frame - 1])]
  ];
  let largestGap = 0;
  let finding = "";
  for (const [name, measure] of stages) {
    addRow(totals, name, measure);
    const gap = measure("zx") - measure("love");
    if (gap > largestGap) {
      largestGap = gap;
      finding = `Across the measured move stages, Ziran’s largest delay over ${game.moves} moves is in ${name.toLowerCase()}, which takes ${gap.toFixed(1)} ms longer than in LÖVE. `;
    }
  }
  const reload = sumMoves((move) => move.reload);
  const encodes = perRun("zx", (run) =>
    run.moves_ms.reduce((sum, move) => sum + move.encodes, 0)
  );
  const share = perRun(
    "zx",
    (run) =>
      (100 * run.moves_ms.reduce((sum, move) => sum + move.encode, 0)) / run.solve_ms
  );
  function relativeTime(id, name) {
    const stock = value(id, "love");
    const elapsed = value(id, "zx");
    if (!stock) {
      return `${elapsed.toFixed(1)} ms of ${name}`;
    }
    const percent = (100 * Math.abs(elapsed - stock)) / stock;
    return percent < 0.05
      ? `the same ${name}`
      : `${percent.toFixed(1)}% ${elapsed < stock ? "less" : "more"} ${name}`;
  }
  const comparison = `From launch to exit, Ziran used ${relativeTime("process_ms", "wall time")} and ${relativeTime("cpu_ms", "CPU time")} compared with LÖVE. `;
  byId("game-finding").textContent =
    `${comparison}${finding}Encoding ${encodes} checkpoints takes ${share.toFixed(0)}% of Ziran’s solve time. That includes rebuilding the original board, which took ${reload("zx").toFixed(1)} ms in Ziran and ${reload("love").toFixed(1)} ms in LÖVE. Move handling excludes saves. Startup JSON includes campaign and sprite data.`;
  byId("intro").textContent =
    `Classic ${game.level} · ${game.moves} moves · ${pairs} pairs · Matching saves`;
  byId("application-summary").textContent =
    `Stock LÖVE 11.5 runs the game in ${data.scenarios[0].runs.love[0].lua_jit} with a bridge for Ziran services. Its costs are included. The two rows excluding writes subtract the time spent writing files during moves from each run before taking the median. They still include save encoding and other I/O. Every run saved normally and rendered ${game.frames} frames, including ${game.result_frames} on the result screen. Lower is better. Expand a row for samples.`;
  byId("game-profile").hidden = false;
}

function showApplication(data) {
  if (
    data.validation?.passed !== true ||
    data.validation?.comparisonComputed !== true ||
    data.participants?.love?.status !== "measured" ||
    data.participants?.zx?.status !== "measured" ||
    data.application?.id !== "shovey" ||
    !Array.isArray(data.metrics) ||
    !data.metrics.length
  ) {
    throw new Error("Invalid application measurement");
  }
  byId("application-date").textContent = measurementDate(data.measured);
  showGameProfile(data);
  const zx = data.participants.zx;
  const profile = zx.execution;
  const heap = profile?.heap;
  const build = data.artifacts.zx;
  const facts = [data.participants.love.instrumentation];
  if (profile) {
    facts.push(
      `A separate replay recorded ${profile.compiled.toLocaleString("en-US")} compiled calls and ${profile.interpreted.toLocaleString("en-US")} interpreted calls in the root runtime.`
    );
  }
  if (heap) {
    facts.push(
      `It allocated ${heap.allocated_objects.toLocaleString("en-US")} VM objects. Garbage collection took ${(heap.gc_ns / 1e6).toFixed(1)} ms across ${heap.collections} pauses.`
    );
  }
  if (build.aot) {
    facts.push(
      `Packaging the instrumented image took ${build.aot.bench_package_seconds.toFixed(1)} s outside the timed runs.`
    );
  }
  byId("application-reference").textContent = facts.join(" ");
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
    const keys = ["zx", "love"];
    const names = { zx: "Ziran", love: "LÖVE" };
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
        element("span", names[key]),
        track,
        element("span", metricValue(medians[key], metric.unit))
      );
      times.append(bar);
    }
    breakdown.append(
      sampleDetails(
        Object.fromEntries(keys.map((key) => [key, metric[key]])),
        metric.unit
      )
    );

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
        : `${lower ? "Lower" : "Higher"}`;
      verdict.append(
        element("strong", `${names[winner]} ${difference} than ${names[loser]}`, winner)
      );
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

async function fetchReport(path, signal) {
  const response = await fetch(path, { cache: "no-cache", signal });
  if (!response.ok) {
    throw new Error(`HTTP ${response.status}`);
  }
  return response.json();
}

async function select(id, platform, kind, aot) {
  request?.abort();
  request = new AbortController();
  const { signal } = request;
  selection = `${kind}/${id}/${platform}/${aot}`;
  byId("game-builds").hidden = true;
  byId("workload-statistics").hidden = kind === "applications";
  byId("build-source").textContent = byId("build-verdict").textContent = "";
  const execution = platform === "windows" ? "wine" : "native";
  const { key, title, intro } = suites[id];
  byId("framework").value = id;
  byId("framework-label").hidden = kind === "applications";
  byId("benchmark-kind").value = kind;
  byId("platform").value = platform;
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
  for (const name of ["score", "results", "application-results", "game-profile"]) {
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
    `tests/benchmarks/applications/run --app shovey --platform ${platform} --runs 7${aot ? " --zx03-aot --cpu-profile" : ""} --output /tmp/shovey-${aot ? "zx03-aot" : "benchmarks"}-${platform}.json`;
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
    let path = record.report,
      data;
    if (id === "shovey" && platform === "linux") {
      const paths = [record.report, record.developmentReport];
      const reports = await Promise.allSettled(
        paths.map(async (url, index) => {
          if (!url) {
            throw new Error("Missing Shovey report");
          }
          const data = await fetchReport(url, signal);
          return { data, score: gameScore(data, index === 1) };
        })
      );
      if (signal.aborted) {
        return;
      }
      const selected = Number(aot);
      showBuilds(reports, selected);
      if (reports[selected].status === "rejected") {
        throw reports[selected].reason;
      }
      data = reports[selected].value.data;
      path = paths[selected];
    } else {
      data = await fetchReport(path, signal);
    }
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
    byId("raw").href = path;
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
  if (url.searchParams.has("execution")) {
    url.searchParams.delete("execution");
    history.replaceState(null, "", url);
  }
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
    const linuxGame = id === "shovey" && platform === "linux";
    const tier = url.searchParams.get("tier") ?? "zx03-aot";
    if (linuxGame && tier !== "zx03-aot" && tier !== "zx02") {
      throw new Error("Unknown Shovey build");
    }
    const aot = linuxGame && tier === "zx03-aot";
    if (selection !== `${kind}/${id}/${platform}/${aot}`) {
      select(id, platform, kind, aot);
    }
  } catch (error) {
    byId("status").hidden = false;
    byId("status").textContent = `Could not load benchmark selection. ${error.message}`;
  }
}

function navigate(change) {
  const url = new URL(location.href);
  change(url.searchParams);
  url.searchParams.delete("tier");
  url.hash = "";
  history.pushState(null, "", url);
  fromLocation();
}

byId("platform").onchange = () =>
  navigate((params) => params.set("platform", byId("platform").value));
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
