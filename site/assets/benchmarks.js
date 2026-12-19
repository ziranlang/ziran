"use strict";

const byId = (id) => document.getElementById(id);
const labels = {
  zx: "Ziran",
  love: "LÖVE",
  react: "React Native",
  clever: "cleverWASM",
  wasm4: "WASM-4",
  cui: "Native CUI",
  mui: "React MUI"
};
const suites = {
  cleverwasm: {
    key: "clever",
    title: "Ziran AOT · cleverWASM JIT",
    intro: "Same modules · Verified return values"
  },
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
    title: "Shovey",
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
let redrawWorkloadChart = () => {};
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

function geometricMean(values) {
  if (!values.length) {
    return null;
  }
  return Math.exp(
    values.reduce((sum, value) => sum + Math.log(value), 0) / values.length
  );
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
  if (other === "clever" && row.unavailable) {
    if (
      data.schema !== 2 ||
      !["unknown", "not_remeasured"].includes(row.unavailable) ||
      row.zx.length ||
      row.clever.length ||
      Object.keys(row.build).length
    ) {
      throw new Error(
        `Unexpected samples or profile for unavailable workload ${row.id}`
      );
    }
    return {
      ...row,
      times,
      result: "error",
      problems: [
        row.unavailable === "unknown"
          ? "Unknown — interrupted packaging; no current timing"
          : "Not remeasured — no current timing",
        ...(row.previous_error ? [`Previous run: ${row.previous_error}`] : [])
      ]
    };
  }
  for (const platform of ["zx", other]) {
    const batches = row[platform];
    if (platform === "zx" && other === "clever" && row.build.error) {
      if (batches.length) {
        throw new Error(
          `Unexpected Ziran samples after failed validation for ${row.id}`
        );
      }
      const reason =
        row.build.error === "Process exit -6"
          ? "Aborted during validation (process exit -6)"
          : row.build.error;
      problems.push(`Ziran — ${reason}`);
      continue;
    }
    if (
      platform === "zx" &&
      other === "clever" &&
      (!Number.isSafeInteger(row.build.compiled) ||
        row.build.compiled <= 0 ||
        !Number.isSafeInteger(row.build.compiled_bodies) ||
        row.build.compiled_bodies <= 0 ||
        row.build.interpreted !== 0)
    ) {
      throw new Error(`Missing fully compiled Ziran profile for ${row.id}`);
    }
    if (
      platform === "zx" &&
      other === "clever" &&
      ![row.build.image_sha256, row.build.aot_sha256].every((hash) =>
        /^[a-f0-9]{64}$/.test(hash)
      )
    ) {
      throw new Error(`Missing Ziran artifact digest for ${row.id}`);
    }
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
  if (value !== undefined && value > 0 && value < 0.001) {
    return `${Math.round(value * 1e6)} ns`;
  }
  return value === undefined ? "—" : `${value.toFixed(value < 1 ? 4 : 3)} ms`;
}

function winner(ratio, other) {
  if (ratio === 1) {
    return `Ziran matches ${labels[other]}`;
  }
  const factor = Math.max(ratio, 1 / ratio);
  const difference = factor < 1.005 ? "<0.5%" : `${factor.toFixed(2)}×`;
  return `${ratio < 1 ? "Ziran" : labels[other]} ${difference} faster`;
}

function workload(row, other, tail) {
  const details = element("details");
  details.dataset.workload = String(row.id ?? row.name);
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
      element("strong", other === "clever" ? "Unpaired" : "Check failed"),
      element("small", "No comparison")
    );
  } else {
    verdict.append(element("strong", winner(row.ratio, other), row.result));
  }
  if (row.mixed) {
    verdict.append(element("small", "Median lead changed across runs"));
  }
  summary.append(work, times, verdict);
  const breakdown = element("div", "", "breakdown");
  if (other === "clever") {
    breakdown.append(
      element(
        "p",
        `Export ${row.export}(${row.args.join(", ")}) · Expected i32 result ${row.expected}`
      )
    );
    if (!row.build.error && !row.unavailable) {
      breakdown.append(
        element(
          "p",
          `Ziran validation · ${row.build.compiled.toLocaleString("en")} compiled entries in ${row.build.compiled_bodies} bodies · ${row.build.interpreted} interpreted`
        )
      );
    }
  }
  for (const message of row.problems || []) {
    breakdown.append(element("p", message));
  }
  for (const note of row.notes || []) {
    breakdown.append(element("p", note, "muted"));
  }
  const complete = ["zx", other].filter(
    (key) =>
      row[key].length &&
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

function showCleverGroups(rows, tail, filter) {
  byId("group-method").textContent =
    `Each matched workload contributes one ${tail ? "p95" : "median"} time ratio. Select a group to see its timings and unpaired results.`;
  const body = byId("group-results");
  body.replaceChildren();
  for (const option of byId("group").options) {
    const group =
      option.value === "all" ? rows : rows.filter((row) => row.group === option.value);
    const matched = group.filter((row) => !row.problems);
    const ratio = geometricMean(matched.map((row) => row.ratio));
    const tr = element("tr");
    const heading = element("th");
    heading.scope = "row";
    const button = element("button", option.text);
    button.type = "button";
    button.onclick = () => {
      byId("group").value = option.value;
      byId("result").value = "all";
      filter();
      byId("group").focus({ preventScroll: true });
      byId("group").closest(".toolbar").scrollIntoView();
    };
    heading.append(button);
    tr.append(heading, element("td", `${matched.length}/${group.length}`));
    for (const key of ["zx", "clever"]) {
      const wins = matched.filter((row) => row.result === key).length;
      tr.append(element("td", matched.length ? String(wins) : "—", key));
    }
    tr.append(
      element(
        "td",
        ratio === null ? "Unpaired" : winner(ratio, "clever"),
        ratio === null || ratio === 1 ? "muted" : ratio < 1 ? "zx" : "clever"
      )
    );
    body.append(tr);
  }
}

function parityGap(ratio) {
  if (ratio === 1) {
    return "At parity";
  }
  return ratio > 1
    ? `${(100 * (1 - 1 / ratio)).toFixed(2)}% less Ziran time needed for parity`
    : `${(100 * (1 - ratio)).toFixed(2)}% less time than the reference`;
}

function chartPoint(node, row, other) {
  const description = `${row.group} / ${row.name}: Ziran ${displayTime(row.times.zx)}, ${labels[other]} ${displayTime(row.times[other])}; ${row.ratio.toFixed(3)}× time. ${parityGap(row.ratio)}`;
  node.setAttribute("tabindex", "0");
  node.setAttribute("role", "button");
  node.setAttribute("aria-label", description);
  node.dataset.workload = String(row.id ?? row.name);
  node.classList.add("workload-point");
  const inspect = () => {
    byId("chart-selection").textContent = description;
    for (const point of document.querySelectorAll(".workload-point")) {
      point.classList.toggle(
        "selected",
        point.dataset.workload === node.dataset.workload
      );
    }
  };
  const open = () => {
    // The overview can point outside the current filters. Reset those filters
    // before locating the actual measured row, never manufacture a chart row.
    const find = () =>
      [...byId("rows").children].find(
        (detail) => detail.dataset.workload === node.dataset.workload
      );
    if (!find()) {
      byId("group").value = "all";
      byId("result").value = "all";
      byId("workload-search").value = "";
      byId("group").onchange();
    }
    const detail = find();
    if (detail) {
      detail.open = true;
      detail.querySelector("summary").focus();
      detail.scrollIntoView({ block: "nearest", behavior: "smooth" });
    }
    inspect();
  };
  node.addEventListener("pointerenter", inspect);
  node.addEventListener("focus", inspect);
  node.addEventListener("click", open);
  node.addEventListener("keydown", (event) => {
    if (["Enter", " "].includes(event.key)) {
      event.preventDefault();
      open();
    }
  });
}

function showExplorer(rows, other, metric) {
  const chart = byId("workload-chart");
  const valid = rows.filter((row) => !row.problems);
  const statuses = [
    [
      "not remeasured",
      rows.filter((row) => row.unavailable === "not_remeasured").length
    ],
    ["unknown", rows.filter((row) => row.unavailable === "unknown").length],
    ["failed / unpaired", rows.filter((row) => row.problems && !row.unavailable).length]
  ].filter(([, count]) => count);
  byId("chart-coverage").textContent =
    `${valid.length} plotted of ${rows.length} selected · ${valid.length * 20} timed samples per engine${statuses.map(([name, count]) => ` · ${count} ${name}`).join("")} · Missing measurements are excluded.`;
  byId("chart-selection").textContent =
    "Focus or point at a workload to inspect. Select it to open its measurements.";
  chart.replaceChildren();
  byId("chart-axis").textContent = "";
  if (!valid.length) {
    chart.append(element("p", "No paired measurements in this selection.", "muted"));
    return;
  }
  const mode = byId("chart-view").value;
  if (mode === "distribution") {
    byId("chart-coverage").textContent += " Vertical placement only separates points.";
  }
  byId("chart-axis").textContent =
    mode === "latency"
      ? `Horizontal: ${labels[other]} time; vertical: Ziran time. Both axes use milliseconds on a log scale. Below the diagonal: Ziran faster.`
      : `Ziran / ${labels[other]} time on a log scale. Left of parity: Ziran faster; right: reference faster.`;
  const ranked = mode === "ranked";
  const width = Math.min(1000, Math.max(200, chart.clientWidth));
  const height = ranked ? Math.max(180, 58 + 24 * valid.length) : 340;
  const svg = svgNode("svg", {
    viewBox: `0 0 ${width} ${height}`,
    role: "group",
    "aria-label": `${metric} ${mode} chart; ${valid.length} paired workloads. Focus a point and press Enter to open its measurements.`
  });
  const left = ranked ? Math.min(200, width * 0.35) : 52,
    right = width - 28,
    top = 24,
    bottom = height - 44;
  const values =
    mode === "latency"
      ? valid.flatMap((row) => [row.times.zx, row.times[other]])
      : valid.map((row) => row.ratio);
  const low = Math.min(
    mode === "latency" ? Infinity : -1,
    Math.floor(Math.log10(Math.min(...values)))
  );
  const high = Math.max(
    mode === "latency" ? -Infinity : 1,
    Math.ceil(Math.log10(Math.max(...values))),
    low + 1
  );
  const x = (value) =>
    left + ((right - left) * (Math.log10(value) - low)) / (high - low);
  const y = (value) =>
    bottom - ((bottom - top) * (Math.log10(value) - low)) / (high - low);
  for (let exponent = low; exponent <= high; exponent++) {
    const value = 10 ** exponent;
    svg.append(
      svgNode("line", {
        x1: x(value),
        x2: x(value),
        y1: top,
        y2: bottom,
        class: "chart-axis"
      })
    );
    svg.append(
      svgNode(
        "text",
        { x: x(value), y: height - 24, "text-anchor": "middle", class: "chart-tick" },
        mode === "latency" ? `${value.toPrecision(1)} ms` : `${value.toPrecision(1)}×`
      )
    );
    if (mode === "latency") {
      svg.append(
        svgNode("line", {
          x1: left,
          x2: right,
          y1: y(value),
          y2: y(value),
          class: "chart-axis"
        })
      );
      svg.append(
        svgNode(
          "text",
          { x: left - 8, y: y(value) + 4, "text-anchor": "end", class: "chart-tick" },
          value.toPrecision(1)
        )
      );
    }
  }
  svg.append(
    svgNode(
      "line",
      mode === "latency"
        ? { x1: left, y1: bottom, x2: right, y2: top, class: "chart-baseline" }
        : { x1: x(1), x2: x(1), y1: top, y2: bottom, class: "chart-baseline" }
    )
  );
  svg.append(
    svgNode(
      "text",
      { x: right, y: 15, "text-anchor": "end", class: "chart-tick" },
      "Parity = equal time"
    )
  );
  const ordered = ranked ? [...valid].sort((a, b) => b.ratio - a.ratio) : valid;
  ordered.forEach((row, index) => {
    const cy =
      mode === "latency"
        ? y(row.times.zx)
        : ranked
          ? top + 12 + 24 * index
          : top + 18 + (index % 13) * ((bottom - top - 36) / 12);
    const cx = x(mode === "latency" ? row.times[other] : row.ratio);
    if (ranked) {
      svg.append(
        svgNode(
          "text",
          { x: left - 10, y: cy + 4, "text-anchor": "end", class: "chart-tick" },
          `${row.group}/${row.name}`.slice(0, Math.floor((left - 16) / 6.5))
        )
      );
      svg.append(
        svgNode("line", {
          x1: x(1),
          x2: cx,
          y1: cy,
          y2: cy,
          class: `ratio-stem ${row.result}`
        })
      );
    }
    const point = svgNode("circle", {
      cx,
      cy,
      r: 5,
      fill: "currentColor",
      class: row.result,
      "data-ratio": row.ratio
    });
    point.append(
      svgNode("title", {}, `${row.name}: ${row.ratio.toFixed(3)}× Ziran time`)
    );
    chartPoint(point, row, other);
    svg.append(point);
  });
  svg.append(
    svgNode(
      "text",
      {
        x: (left + right) / 2,
        y: height - 4,
        "text-anchor": "middle",
        class: "chart-tick"
      },
      mode === "latency" ? "Reference time (ms, log scale)" : "Time ratio (log scale)"
    )
  );
  chart.append(svg);
}

function showScore(rows, other, tail, data) {
  byId("metric-title").textContent =
    `Ziran vs ${labels[other]} · ${tail ? "p95" : "median"}`;
  byId("tie-label").textContent = tail ? "Equal p95 times" : "Equal medians";
  const valid = rows.filter(
    (row) => !row.problems && Number.isFinite(row.ratio) && row.ratio > 0
  );
  const ratios = valid.map((row) => row.ratio);
  const charts = byId("aggregate-charts");
  charts.replaceChildren();
  for (const [name, ratio] of [
    ["Median", ratios.length ? median(ratios) : null],
    ["Geometric mean", geometricMean(ratios)]
  ]) {
    const figure = element("figure", "", "comparison-chart");
    figure.dataset.statistic = name;
    figure.dataset.ratio = ratio === null ? "" : String(ratio);
    figure.append(element("figcaption", name));
    if (ratio === null) {
      figure.append(element("strong", "No paired results"));
    } else {
      figure.append(element("strong", winner(ratio, other), ratio <= 1 ? "zx" : other));
      figure.append(
        element("span", `${ratio.toFixed(3)}× Ziran time`, "ratio-value"),
        element("small", parityGap(ratio), "parity-gap")
      );
    }
    charts.append(figure);
  }
  const samples = element("figure", "", "samples-chart");
  samples.append(element("figcaption", "Paired samples"));
  samples.append(
    element(
      "strong",
      `${(valid.length * data.pairs * data.samples).toLocaleString("en")} per engine`
    ),
    element(
      "small",
      `${valid.length} matched workloads × ${data.pairs} pairs × ${data.samples} samples`,
      "muted"
    )
  );
  const checks = element("figure", "", "checks-chart");
  const excluded = other === "clever" ? "unpaired" : "failed";
  checks.append(element("figcaption", other === "clever" ? "Matched" : "Validated"));
  const svg = svgNode("svg", {
    viewBox: "0 0 100 100",
    role: "img",
    "aria-label": `${valid.length} of ${rows.length} workloads passed; ${rows.length - valid.length} ${excluded}`
  });
  svg.append(svgNode("circle", { cx: 50, cy: 50, r: 39, class: "check-track" }));
  svg.append(
    svgNode("circle", {
      cx: 50,
      cy: 50,
      r: 39,
      pathLength: 100,
      "stroke-dasharray": `${rows.length ? (100 * valid.length) / rows.length : 0} 100`,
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
  checks.append(
    svg,
    element("span", `${rows.length - valid.length} ${excluded}`, "muted")
  );
  charts.append(samples, checks);
  const distribution = byId("ratio-distribution");
  distribution.replaceChildren(
    element("figcaption", "Workloads · log scale · ← Ziran faster")
  );
  if (valid.length) {
    const low = Math.min(-1, Math.floor(Math.log2(Math.min(...ratios))));
    const high = Math.max(1, Math.ceil(Math.log2(Math.max(...ratios))));
    const x = (value) => 24 + (372 * (Math.log2(value) - low)) / (high - low);
    const plot = svgNode("svg", {
      viewBox: "0 0 420 76",
      role: "group",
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
          `${row.name}: Ziran ${Math.max(row.ratio, 1 / row.ratio).toFixed(2)}× ${row.ratio < 1 ? "faster" : row.ratio > 1 ? "slower" : "equal"} vs ${labels[other]}`
        )
      );
      chartPoint(dot, row, other);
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

// Validate the complete current measurement batch before displaying any claim.
const archivedClever =
  "b70c448830c04cf0a94beddbc8f16a60f09ea382899e56696cbe42dd3c130cf5";

function verifyCleverReport(full, reportHash) {
  const format = reportHash === archivedClever ? "ZX04" : "ZX01";
  if (full.ziran?.format !== format) {
    throw new Error("Expected a verified ZX01 cleverWASM report");
  }
  if (full.schema !== 2) {
    throw new Error("Expected current benchmark schema 2");
  }
  const counts = { matched: 0, unknown: 0, not_remeasured: 0, failed: 0 };
  for (const row of full.workloads) {
    const measurement = compare(row, full, "clever", median);
    if (row.unavailable) {
      counts[row.unavailable]++;
    } else {
      counts[measurement.problems ? "failed" : "matched"]++;
      if (
        !row.build.error &&
        (!Number.isFinite(Date.parse(row.measured)) ||
          !/^[a-f0-9]{64}$/.test(row.build.profile_sha256))
      ) {
        throw new Error(`Missing current measurement provenance for ${row.id}`);
      }
    }
  }
  if (
    full.matched !== counts.matched ||
    full.unknown !== counts.unknown ||
    full.attempted !== counts.matched + counts.failed ||
    full.unpaired !== counts.failed + counts.unknown + counts.not_remeasured ||
    Object.values(counts).reduce((a, b) => a + b, 0) !== full.workloads.length
  ) {
    throw new Error("Inconsistent current measurement counts");
  }
  const inputs = new Map(full.workloads.map((row) => [row.id, row]));
  if (inputs.size !== 162 || full.workloads.length !== 162) {
    throw new Error("Incomplete cleverWASM corpus");
  }
  const { concurrent_load: loads = [], unpaired_causes: causes = {} } =
    full.disclosures ?? {};
  for (const load of loads) {
    if (
      !load.label ||
      !load.cpus ||
      !(Date.parse(load.start) <= Date.parse(load.end)) ||
      !Array.isArray(load.rows) ||
      load.rows.some((id) => !inputs.has(id))
    ) {
      throw new Error("Invalid concurrent load disclosure");
    }
  }
  for (const id of Object.keys(causes)) {
    const row = inputs.get(id);
    if (!row || (!row.build.error && !row.unavailable)) {
      throw new Error(`Cause disclosed for a paired workload: ${id}`);
    }
  }
}

function utcClock(value) {
  return new Date(value).toISOString().slice(11, 19);
}

function cleverNotes(row, data) {
  const notes = [];
  const cause = data.disclosures?.unpaired_causes?.[row.id];
  if (cause) {
    notes.push(cause);
  }
  for (const load of data.disclosures?.concurrent_load ?? []) {
    if (load.rows.includes(row.id)) {
      const cpuLabel = /[-,]/.test(load.cpus) ? "CPUs" : "CPU";
      notes.push(
        `Measured while ${load.label} ran on ${cpuLabel} ${load.cpus} (${utcClock(load.start)}–${utcClock(load.end)} UTC). Timing stayed on CPU ${data.affinity}.`
      );
    }
  }
  return notes;
}

function showCleverNotes(rows, data) {
  const unpaired = rows.filter((row) => row.problems);
  byId("clever-unpaired-title").textContent = `Unpaired workloads · ${unpaired.length}`;
  byId("clever-unpaired").replaceChildren(
    ...unpaired.map((row) => {
      const cause = data.disclosures?.unpaired_causes?.[row.id];
      return element(
        "li",
        [row.id, ...row.problems, cause].filter(Boolean).join(" · ")
      );
    })
  );
  const loads = data.disclosures?.concurrent_load ?? [];
  const note = byId("clever-load");
  note.textContent = loads
    .map((load) => {
      const count = load.rows.length;
      const cpuLabel = /[-,]/.test(load.cpus) ? "CPUs" : "CPU";
      const overlap =
        count === 1
          ? "One workload attempt overlaps it; its timing is included and marked."
          : `The attempts of ${count} workloads overlap it; their timings are included and marked.`;
      return `${load.label[0].toUpperCase()}${load.label.slice(1)} ran on ${cpuLabel} ${load.cpus} from ${utcClock(load.start)} to ${utcClock(load.end)} UTC. ${overlap}`;
    })
    .join(" ");
  note.hidden = !loads.length;
}

function show(data, other) {
  if (
    !data.workloads.length ||
    data.pairs !== 4 ||
    data.samples !== 5 ||
    data.warmups !== (other === "clever" ? 3 : 2)
  ) {
    throw new Error("Unexpected benchmark design");
  }
  const workloads = [...data.workloads];
  if (other === "love") {
    const names = new Set(workloads.map((row) => row.name?.trim()));
    if (
      workloads.length !== 24 ||
      names.size !== workloads.length ||
      names.has("") ||
      names.has(undefined)
    ) {
      throw new Error("Expected 24 distinct LÖVE workloads");
    }
    byId("love-source").href =
      `https://git.waozi.xyz/ziran/ziran/src/commit/${data.ziran.base}/tests/benchmarks/love`;
    byId("love-module").href =
      `https://git.waozi.xyz/ziran/love/src/commit/${data.module.base}`;
  }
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
    other === "clever"
      ? [
          ["Host", `${data.cpu} · CPU ${data.affinity} · Linux`],
          [
            `${data.ziran.format} AOT`,
            `${data.image_compiler ? `Compiler SHA-256 ${data.image_compiler.slice(0, 12)}` : revision(data.ziran)} · wasm2c 1.0.39 → C99`
          ],
          ["cleverWASM JIT", data.clever.slice(0, 12)],
          ["wasm.fyi", data.corpus.slice(0, 12)],
          ["Time limit", `${data.timeout} s per process`]
        ]
      : other === "mui"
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
                ...(data.timing
                  ? [
                      [
                        "Timing",
                        `${data.timing.repetitions} calls per sample · normalized per 96 draws`
                      ]
                    ]
                  : []),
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
                  ["ZX image SHA-256", data.sha256["scenes.zx"]]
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
    if (other === "love") {
      const matched = rows.filter((row) => !row.problems).length;
      const samples = matched * data.pairs * data.samples * 2;
      byId("intro").textContent =
        `Same Lua · ${matched} of ${rows.length} workloads verified · ${samples} timed samples across both runtimes`;
    }
    if (other === "clever") {
      rows = rows.map((row) => ({ ...row, notes: cleverNotes(row, data) }));
      showCleverNotes(rows, data);
      const matched = rows.filter((row) => !row.problems);
      const wins = (key) => matched.filter((row) => row.result === key).length;
      byId("intro").textContent =
        `Warm calls · ${matched.length} of ${rows.length} workloads matched · Ziran wins ${wins("zx")} · cleverWASM wins ${wins(other)} · ${rows.length - matched.length} unpaired`;
      showCleverGroups(rows, tail, filter);
      rows.sort((a, b) => Number(!!a.problems) - Number(!!b.problems));
    }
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
    const query = byId("workload-search").value.trim().toLowerCase();
    const selected = rows.filter(
      (row) =>
        (group === "all" || row.group === group) &&
        (!query ||
          `${row.group} ${row.name} ${row.work}`.toLowerCase().includes(query)) &&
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
    redrawWorkloadChart = () => showExplorer(selected, other, metric.value);
    redrawWorkloadChart();
    byId("count").textContent = selected.length
      ? `${selected.length} of ${rows.length} workloads`
      : "No matching workloads";
  }
  for (const id of ["group", "result", "order", "chart-view"]) {
    byId(id).onchange = filter;
  }
  byId("workload-search").oninput = filter;
  measure();
  byId("score").hidden = false;
  byId("results").hidden = false;
  redrawWorkloadChart();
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

// Recompute every per-run chart value from the same raw events used by the
// timeline. The harness rounds measurements to four decimal places.
function validateGameSeries(run, reference, metrics, side, index) {
  const { frames, moves_ms: moves, startup } = run;
  const valid = (value) => Number.isFinite(value) && value >= 0;
  if (
    ![frames.intervals_ms, frames.updates_ms, frames.draws_ms].every((series) =>
      series.every(valid)
    ) ||
    moves?.length !== run.game.moves ||
    run.game.keys?.length !== run.game.moves ||
    !moves.every(
      (move, i) =>
        move.key === run.game.keys[i] &&
        Number.isInteger(move.frame) &&
        move.frame > (i ? moves[i - 1].frame : 1) &&
        move.frame <= frames.total &&
        move.frame === reference[i].frame &&
        [move.total, move.encode, move.reload, move.write].every(valid) &&
        move.write > 0 &&
        move.encodes === 1
    )
  ) {
    throw new Error("Invalid Shovey frame or move samples");
  }
  const ms = moves.reduce((sum, move) => sum + move.write, 0);
  if (ms >= run.seconds * 1000 || ms > run.solve_ms) {
    throw new Error("Impossible Shovey move write total");
  }
  const check = (id, value, unit = "ms") => {
    const metric = metrics.get(id);
    if (
      !valid(value) ||
      metric?.unit !== unit ||
      metric.lowerIsBetter !== true ||
      Math.abs(metric[side][index] - value) > 0.000050001
    ) {
      throw new Error(`Inconsistent Shovey measurement for ${id}`);
    }
  };
  check("cpu_ms", run.cpu_ms);
  check("startup_first_draw_completed_ms", startup.process_to_first_draw_completed_ms);
  check("entry_evaluation_ms", startup.entry_evaluation_ms);
  check("load_ms", startup.love_load_ms);
  for (const key of ["campaign", "json", "atlas", "atlasJson", "images"]) {
    check(`load_${key}_ms`, startup.parts_ms[key]);
  }
  check("solve_ms", run.solve_ms);
  for (const key of ["total", "encode", "reload", "write"]) {
    check(`move_${key}_ms`, median(moves.map((move) => move[key])));
  }
  check("move_draw_ms", median(moves.map((move) => frames.draws_ms[move.frame - 1])));
  check(
    "move_frame_ms",
    median(moves.map((move) => frames.intervals_ms[move.frame - 2]))
  );
  for (const [key, values] of [
    ["frame_interval", frames.intervals_ms],
    ["draw", frames.draws_ms],
    ["update", frames.updates_ms]
  ]) {
    check(`${key}_median_ms`, median(values));
    check(`${key}_p95_ms`, p95(values));
  }
  const slow = frames.intervals_ms.filter((t) => t > 33.333).length;
  check("jank_percent", (100 * slow) / frames.intervals_ms.length, "percent");
  check("peak_process_rss_bytes", run.memory.peak_rss_bytes, "bytes");
}

// Never reuse another build’s reference. Compute the verdict in the harness’s
// integer microseconds before rounding anything for display.
function gameScore(data, metrics, format) {
  const checks = data.validation?.checks;
  const runs = data.scenarios?.[0]?.runs;
  const metric = metrics.get("process_ms");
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
    score?.configuration !== `${format.toLowerCase()}-aot` ||
    score.metric !== "process_ms" ||
    score.matches_production_format !== true ||
    artifacts?.image?.format !== format ||
    artifacts.bench_image?.format !== format ||
    !/^[0-9a-f]{64}$/.test(artifacts.aot?.bench_sha256) ||
    artifacts.runtime_files?.["program.so"]?.sha256 !== artifacts.aot.bench_sha256 ||
    profile?.cpu?.program_sha256 !== artifacts.aot.bench_sha256 ||
    !Number.isSafeInteger(profile.cpu.samples) ||
    profile.cpu.samples <= 0 ||
    !data.participants.zx.revisions?.shovey?.commit ||
    data.participants.zx.revisions.shovey.commit !==
      data.participants.love?.revisions?.shovey?.commit ||
    profile?.tier !== "compiled" ||
    !(profile.compiled > 0) ||
    profile.interpreted !== 0
  ) {
    throw new Error("Unverified Shovey build or execution tier");
  }
  const heap = profile.heap;
  if (
    ![artifacts.build_seconds, artifacts.aot.bench_package_seconds].every(
      (value) => Number.isFinite(value) && value > 0
    ) ||
    ![
      heap?.allocated_objects,
      heap?.collections,
      heap?.gc_ns,
      heap?.longest_gc_ns
    ].every((value) => Number.isSafeInteger(value) && value >= 0) ||
    heap.longest_gc_ns > heap.gc_ns
  ) {
    throw new Error("Incomplete Shovey build or heap profile");
  }
  const times = {};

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
          run.frames?.total !== run.game.frames ||
          run.frames.intervals_ms?.length !== run.game.frames - 1 ||
          run.frames.updates_ms?.length !== run.game.frames ||
          run.frames.draws_ms?.length !== run.game.frames ||
          (side === "love" &&
            (!run.lua_jit?.startsWith("LuaJIT ") || run.jit_enabled !== true)) ||
          !Number.isSafeInteger(us) ||
          us <= 0 ||
          us / 1000 !== metric[side][i]
        ) {
          throw new Error("Invalid Shovey timing or game state");
        }
        validateGameSeries(run, runs.zx[0].moves_ms, metrics, side, i);
        return us;
      })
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
  return times;
}

// Only the byte-exact 17 December report predates the format rename.
// Never relabel a capture or change the parent digest on its phase report.
const archivedShovey =
  "d643d8846984608576750de1d4e5f9dc46f26ba0db8cd415a4a0836be2f1d2d8";
const gameNames = { zx: "Ziran", love: "LÖVE" };

function raceBars(title, values, format, showWinner = true) {
  const chart = element("figure", "", "race");
  const heading = element("figcaption", title);
  const winner =
    values.zx === values.love ? null : values.zx < values.love ? "zx" : "love";
  if (showWinner) {
    heading.append(
      element("b", winner ? `${gameNames[winner]} wins` : "Tie", winner || "muted")
    );
  }
  chart.append(heading);
  const maximum = Math.max(values.zx, values.love);
  for (const key of ["zx", "love"]) {
    const row = element("div", "", "race-row " + key);
    const bar = element("span");
    bar.style.setProperty("--fill", `${maximum ? (values[key] / maximum) * 100 : 0}%`);
    row.append(
      element("span", gameNames[key]),
      bar,
      element("strong", format(values[key]))
    );
    chart.append(row);
  }
  return chart;
}

// Both players follow the same authored input on the same frames. Plot each
// original sample at its ordinal position, including the result screen.
function gameTimeline(runs, selectPair) {
  const pair = byId("timeline-pair");
  const metric = byId("timeline-metric");
  const scrub = byId("timeline-position");
  const plot = byId("timeline-plot");
  const caption = byId("timeline-values");
  const engines = Object.keys(gameNames);
  pair.replaceChildren(
    ...runs.zx.map((run) => new Option(`Run ${run.run}`, run.run - 1))
  );
  pair.onchange = () => selectPair(pair.selectedIndex);
  metric.onchange = () => draw(pair.selectedIndex);
  let frame = runs.zx[0].moves_ms[0].frame;
  function draw(index) {
    pair.selectedIndex = index;
    const key = metric.value;
    const { frames, moves_ms: moves } = runs.zx[index];
    const byFrame = Array.isArray(frames[key]);
    const start = key === "intervals_ms" ? 2 : 1;
    const samples = engines.map((engine) => {
      const run = runs[engine][index];
      return byFrame ? run.frames[key] : run.moves_ms.map((move) => move[key]);
    });
    const count = samples[0].length;
    const maximum = Math.max(...samples.flat());
    const x = (i) => (1000 * i) / (count - 1);
    const y = (time) => 100 - (100 * time) / (maximum || 1);
    const cursor = svgNode("line", {
      y1: 0,
      y2: 100,
      stroke: "currentColor",
      "vector-effect": "non-scaling-stroke"
    });
    plot.replaceChildren(
      ...samples.map((values, i) =>
        svgNode("polyline", {
          class: engines[i],
          points: values.map((time, j) => `${x(j)},${y(time)}`).join(" "),
          fill: "none",
          stroke: "currentColor",
          "stroke-width": 2,
          "vector-effect": "non-scaling-stroke"
        })
      ),
      cursor
    );
    byId("timeline-peak").textContent = `Peak ${displayTime(maximum)}`;
    byId("timeline-start").textContent = byFrame ? `Frame ${start}` : "Move 1";
    byId("timeline-end").textContent = byFrame
      ? `Frame ${frames.total}`
      : `Move ${count}`;
    scrub.max = count - 1;
    function inspect(i) {
      scrub.value = i;
      cursor.setAttribute("x1", x(i));
      cursor.setAttribute("x2", x(i));
      frame = byFrame ? i + start : moves[i].frame;
      const move = moves.findIndex((m) => m.frame === frame);
      const title =
        move < 0
          ? `Frame ${frame}`
          : `Frame ${frame} · Move ${move + 1} · ${moves[move].key}`;
      const labels = samples.map(
        (series, j) => `${gameNames[engines[j]]} ${displayTime(series[i])}`
      );
      caption.replaceChildren(
        element("span", title),
        ...labels.map((label, j) => element("strong", label, engines[j]))
      );
      scrub.setAttribute("aria-valuetext", [title, ...labels].join(", "));
    }
    scrub.oninput = () => inspect(scrub.valueAsNumber);
    const locate = (event) => {
      const box = plot.getBoundingClientRect();
      inspect(
        Math.round(
          Math.max(0, Math.min(1, (event.clientX - box.left) / box.width)) * (count - 1)
        )
      );
    };
    plot.onpointerdown = locate;
    plot.onpointermove = locate;
    const next = moves.findIndex((move) => move.frame >= frame);
    inspect(byFrame ? Math.max(0, frame - start) : next < 0 ? count - 1 : next);
  }
  return draw;
}

const sha = (s) => typeof s === "string" && /^[0-9a-f]{64}$/.test(s);

// The instrumented replay is a separate experiment. Match the exact scored
// report, harness and output before comparing any of its intervals.
function showCampaignPhases(data, phases, reportHash) {
  const { columns, samples } = phases;
  const engines = Object.keys(gameNames);
  const pairs = data.performance.pairs;
  const valid = (row) =>
    Array.isArray(row) &&
    row.length === 6 &&
    row.every((ms) => Number.isFinite(ms) && ms > 0) &&
    Math.abs(row.slice(0, 5).reduce((sum, ms) => sum + ms, 0) - row[5]) < 1e-5;
  if (
    phases.report_sha256 !== reportHash ||
    phases.rows_sha256 !== data.campaign_replay.runs.zx[0].rows_sha256 ||
    !sha(phases.harness_sha256) ||
    !Number.isFinite(Date.parse(phases.measured)) ||
    !["source", "image", "love", "aot"].every((key) =>
      sha(phases.artifacts?.[`${key}_sha256`])
    ) ||
    phases.harness_sha256 !== data.inputs.harness["shovey/phases.py"] ||
    phases.unit !== "ms" ||
    JSON.stringify(columns) !==
      JSON.stringify(["setup", "actions", "encode", "print", "other", "total"]) ||
    pairs !== 7 ||
    !engines.every(
      (key) =>
        Array.isArray(samples?.[key]) &&
        samples[key].length === pairs &&
        samples[key].every(valid)
    )
  ) {
    throw new Error("The campaign breakdown does not match the measured game");
  }
  const table = byId("current-phase-times");
  table.replaceChildren();
  const addRow = (label, values) => {
    const row = table.insertRow();
    const heading = element("th", label);
    heading.scope = "row";
    row.append(heading, ...values.map((ms) => element("td", ms.toFixed(3))));
  };
  const [zx, love] = engines.map((key) => {
    const values = columns.map((_, i) => median(samples[key].map((row) => row[i])));
    addRow(`${gameNames[key]} median`, values);
    return values;
  });
  for (let i = 0; i < pairs; i++) {
    for (const key of i % 2 ? ["love", "zx"] : engines) {
      addRow(`${i + 1} · ${gameNames[key]}`, samples[key][i]);
    }
  }
  const labels = [
    "Board setup",
    "Move processing",
    "Encoding final states",
    "Printing results",
    "Other time"
  ];
  const gaps = labels.map((_, i) => zx[i] - love[i]);
  const largest = gaps.indexOf(Math.max(...gaps));
  const times = (i) =>
    `${zx[i].toFixed(1)} ms in Ziran and ${love[i].toFixed(1)} ms in LÖVE`;
  byId("phase-summary").textContent =
    (gaps[largest] > 0 ? `${labels[largest]} accounted for the largest gap. ` : "") +
    `Playing all ${data.campaign_replay.levels.reduce((total, row) => total + row.actions, 0).toLocaleString("en-US")} actions took ${times(1)}. Board setup took ${times(0)}. ` +
    `Encoding the final states took ${times(2)}.`;
}

function showCampaign(campaign, pairs) {
  const section = byId("game-campaign");
  if (!campaign) {
    throw new Error("Missing Shovey campaign replay");
  }
  const { levels, runs } = campaign;
  const digest = runs?.zx?.[0]?.rows_sha256;
  const positive = (n) => Number.isSafeInteger(n) && n > 0;
  if (
    !sha(digest) ||
    !sha(campaign.harness_sha256) ||
    levels?.length !== 176 ||
    !levels.every(
      (row, i) =>
        row.level === (i === 175 ? 1003 : i + 1) &&
        positive(row.actions) &&
        positive(row.moves) &&
        positive(row.changed) &&
        row.changed <= row.actions &&
        sha(row.state_sha256)
    )
  ) {
    throw new Error("Invalid Shovey campaign results");
  }
  const engines = Object.keys(gameNames);
  for (const key of engines) {
    if (
      runs[key]?.length !== pairs ||
      !runs[key].every(
        (run, i) =>
          run.index === i + 1 &&
          run.position === ((i % 2 === 0) === (key === "zx") ? 1 : 2) &&
          positive(run.elapsed_us) &&
          positive(run.cpu_us) &&
          positive(run.peak_rss_bytes) &&
          run.rows_sha256 === digest
      )
    ) {
      throw new Error("Mismatched Shovey campaign replay");
    }
  }
  const elapsed = engines.map((key) => median(runs[key].map((row) => row.elapsed_us)));
  const winner = elapsed[0] < elapsed[1] ? "Ziran" : "LÖVE";
  const verdict =
    elapsed[0] === elapsed[1]
      ? "Both players took the same time."
      : `${winner} was ${(Math.max(...elapsed) / Math.min(...elapsed)).toFixed(2)}× faster.`;
  section.hidden = byId("campaign-link").hidden = false;
  const actions = levels.reduce((sum, row) => sum + row.actions, 0);
  byId("campaign-description").textContent =
    `${verdict} Both players won all 175 Classic levels and the chest level. All ${2 * pairs} runs replayed ${actions.toLocaleString("en-US")} actions and matched every final board. This separate test includes startup and exits before normal rendering and save writes.`;
  const level = byId("campaign-level");
  level.replaceChildren(
    ...levels.map(
      ({ level }) => new Option(level === 1003 ? "Chest" : `Classic ${level}`, level)
    )
  );
  level.onchange = () => {
    const row = levels[level.selectedIndex];
    byId("campaign-counts").value =
      `${row.actions} actions · ${row.changed} changed the board · ${row.moves} moves`;
    // Let the digest wrap on small screens without adding characters to copied text.
    byId("campaign-hash").replaceChildren(
      ...row.state_sha256.match(/.{8}/g).flatMap((part) => [part, element("wbr")])
    );
  };
  level.onchange();
  const charts = byId("campaign-charts");
  charts.replaceChildren();
  for (const [field, title, unit] of [
    ["elapsed_us", "Campaign replay", "ms"],
    ["cpu_us", "CPU time", "ms"],
    ["peak_rss_bytes", "Peak memory", "bytes"]
  ]) {
    const series = Object.fromEntries(
      engines.map((key) => [
        key,
        runs[key].map((run) => run[field] / (unit === "ms" ? 1000 : 1))
      ])
    );
    const values = Object.fromEntries(engines.map((key) => [key, median(series[key])]));
    const card = element("div");
    card.append(
      raceBars(title, values, (value) => metricValue(value, unit)),
      sampleDetails(series, unit)
    );
    charts.append(card);
  }
  return elapsed;
}

// Interval zero ends at frame two. Keep the winning frame separate so
// its one-off cost is visible alongside the ordinary move intervals.
function gameStages(run) {
  const intervals = run.frames.intervals_ms;
  const first = run.moves_ms[0].frame - 2;
  const win = run.moves_ms.at(-1).frame - 2;
  const sum = (values) => values.reduce((total, ms) => total + ms, 0);
  const stages = [
    run.startup.process_to_first_draw_completed_ms,
    sum(intervals.slice(0, first)),
    sum(intervals.slice(first, win)),
    intervals[win],
    sum(intervals.slice(win + 1))
  ];
  const elapsed = run.seconds * 1000;
  const remainder = elapsed - sum(stages);
  if (!run.game.won || !(remainder >= 0)) {
    throw new Error("Inconsistent Shovey game boundaries");
  }
  return [...stages, remainder, elapsed];
}

function gameBreakdown(runs) {
  const moves = runs.zx[0].moves_ms;
  const win = moves.at(-1).frame;
  const names = [
    "Launch to first draw",
    "Before the first move",
    `Moves 1–${moves.length - 1}`,
    `Winning frame · ${win}`,
    `${runs.zx[0].frames.total - win} frames after the win`,
    "Remaining process time",
    "Total"
  ];
  const sides = [runs.zx.map(gameStages), runs.love.map(gameStages)];
  const table = byId("stage-times");
  table.replaceChildren();
  const cells = names.map((name, i) => {
    const row = table.insertRow();
    const heading = element("th", name);
    heading.scope = "row";
    row.append(heading);
    for (const side of sides) {
      row.insertCell().textContent = median(side.map((run) => run[i])).toFixed(3);
    }
    return sides.map(() => row.insertCell());
  });
  return (pair) => {
    byId("stage-pair").textContent = `Run ${pair + 1}`;
    cells.forEach((row, i) =>
      row.forEach((cell, j) => {
        cell.textContent = sides[j][pair][i].toFixed(3);
      })
    );
  };
}

function showGameProfile(data, format) {
  const runs = data.scenarios[0].runs;
  const pairs = runs.zx.length;
  const game = data.validation.checks.end_state;
  const engines = Object.keys(gameNames);
  const metrics = new Map(data.metrics.map((metric) => [metric.id, metric]));
  if (metrics.size !== data.metrics.length) {
    throw new Error("Duplicate Shovey measurements");
  }
  const payload = metrics.get("payload_bytes");
  if (
    payload?.unit !== "bytes" ||
    !engines.every(
      (key) => Number.isSafeInteger(payload[key]?.[0]) && payload[key][0] > 0
    )
  ) {
    throw new Error("Missing Shovey benchmark footprint");
  }
  for (const metric of metrics.values()) {
    const count = metric.id === "payload_bytes" ? 1 : pairs;
    if (
      metric.error ||
      !["ms", "bytes", "percent"].includes(metric.unit) ||
      !engines.every(
        (key) =>
          metric[key]?.length === count &&
          metric[key].every((value) => Number.isFinite(value) && value >= 0)
      )
    ) {
      throw new Error(`Missing verified measurements for ${metric.name}`);
    }
  }
  const times = gameScore(data, metrics, format);
  byId("suite").textContent =
    format === "ZX01" ? "Shovey · ZX01" : "Shovey · Archived ZX04 result";
  const campaignTimes = showCampaign(data.campaign_replay, pairs);
  const winner = times.zx === times.love ? null : times.zx < times.love ? "zx" : "love";
  const ratio = Math.max(times.zx, times.love) / Math.min(times.zx, times.love);
  const verdict = element(
    "strong",
    winner ? `${gameNames[winner]} is ${ratio.toFixed(2)}× faster` : "Same median time",
    winner || "muted"
  );
  const result = byId("game-result");
  const seconds = (us) => `${(us / 1e6).toFixed(3)} s`;
  const samples = metrics.get("process_ms");
  const hits = samples.zx.filter(
    (v, i) => 2 * Math.round(v * 1000) <= Math.round(samples.love[i] * 1000)
  ).length;
  const target = element(
    "p",
    `2× target ${data.performance.verdict} on medians · ${hits} of ${pairs} pairs reached 2×`
  );
  const margin = (times.zx - Math.floor(times.love / 2)) / 1000;
  if (margin > 0) {
    target.append(
      ` At this LÖVE median, Ziran needs to save ${margin.toFixed(3)} ms to reach 2×.`
    );
  }
  result.replaceChildren(
    verdict,
    raceBars("Median game time", times, seconds, false),
    target
  );
  const graph = byId("game-profile");
  const ceiling = Math.max(...samples.zx, ...samples.love);
  const bars = element("div", "", "pairs");
  const note = element("output", "", "pair-note");
  const drawStages = gameBreakdown(runs);
  const selectPair = (i) => {
    drawTimeline(i);
    drawStages(i);
    for (const button of bars.children) {
      button.setAttribute("aria-pressed", String(button === bars.children[i]));
    }
    note.replaceChildren(
      `Run ${i + 1} · ${(samples.love[i] / samples.zx[i]).toFixed(2)}× LÖVE/Ziran`,
      ...engines.map((key) =>
        element(
          "strong",
          `${gameNames[key]} ${(samples[key][i] / 1000).toFixed(3)} s`,
          key
        )
      )
    );
  };
  for (let i = 0; i < pairs; i++) {
    const pair = element("button");
    pair.type = "button";
    pair.setAttribute(
      "aria-label",
      `Run ${i + 1}, Ziran ${samples.zx[i]} ms, LÖVE ${samples.love[i]} ms`
    );
    for (const key of engines) {
      const bar = element("span", "", key);
      bar.style.height = `${(100 * samples[key][i]) / ceiling}%`;
      pair.append(bar);
    }
    pair.append(element("small", String(i + 1)));
    pair.onclick = pair.onfocus = pair.onpointerenter = () => selectPair(i);
    bars.append(pair);
  }
  const wins = samples.zx.filter((v, i) => v < samples.love[i]).length;
  const losses = samples.zx.filter((v, i) => v > samples.love[i]).length;
  const heading = element("h2", "Paired runs");
  heading.append(element("small", `Wins · Ziran ${wins} · LÖVE ${losses}`));
  graph.replaceChildren(heading, bars, note);
  const drawTimeline = gameTimeline(runs, selectPair);
  selectPair(0);
  const charts = byId("game-metrics");
  charts.replaceChildren();
  for (const [id, title] of [
    ["startup_first_draw_completed_ms", "First frame"],
    ["solve_ms", "Level solve"],
    ["frame_interval_p95_ms", "Frame time · p95"],
    ["cpu_ms", "CPU time"],
    ["peak_process_rss_bytes", "Peak memory"],
    ["payload_bytes", "Package size"]
  ]) {
    const metric = metrics.get(id);
    const values = Object.fromEntries(engines.map((key) => [key, median(metric[key])]));
    charts.append(
      raceBars(title, values, (value) =>
        metric.unit === "bytes"
          ? `${(value / 1048576).toFixed(1)} MiB`
          : `${value.toFixed(1)} ms`
      )
    );
  }
  for (const [container, ids] of [
    [
      "gameplay-metrics",
      [
        "move_total_ms",
        "move_encode_ms",
        "move_reload_ms",
        "move_write_ms",
        "move_draw_ms",
        "frame_interval_median_ms"
      ]
    ],
    [
      "loading-metrics",
      [
        "load_ms",
        "load_campaign_ms",
        "load_json_ms",
        "load_atlas_ms",
        "load_atlasJson_ms",
        "load_images_ms"
      ]
    ]
  ]) {
    const grid = byId(container);
    grid.replaceChildren();
    for (const id of ids) {
      const metric = metrics.get(id);
      const values = Object.fromEntries(
        engines.map((key) => [key, median(metric[key])])
      );
      grid.append(raceBars(metric.name.replace(/ · median$/, ""), values, displayTime));
    }
  }
  byId("intro").textContent =
    `Classic ${game.level} · ${game.moves} moves · ${game.frames} frames`;
  const stock = data.participants.love;
  const version = stock.version.replace(/^LOVE /, "LÖVE ").split(" (")[0];
  byId("platform-note").textContent =
    `${measurementDate(data.measured)} · Linux · ${format} AOT vs ${version} + LuaJIT`;
  const totalWrites = (run) => run.moves_ms.reduce((sum, move) => sum + move.write, 0);
  const writes = engines.map((key) => median(runs[key].map(totalWrites)));
  const remaining = engines.map((key) =>
    median(runs[key].map((run) => 1000 * run.seconds - totalWrites(run)))
  );
  result.append(
    element(
      "p",
      `Save writes took ${displayTime(writes[0])} in Ziran and ${displayTime(writes[1])} in LÖVE. Subtracting them from each run gives a ${(remaining[1] / remaining[0]).toFixed(2)}× LÖVE to Ziran time ratio. The headline includes writes.`,
      "muted"
    )
  );
  // Add the two non-overlapping parsers within each run before taking the
  // median. The level solve already includes drawing and checkpoint writes.
  const [zxJson, loveJson] = engines.map((key) =>
    median(
      runs[key].map(({ startup: { parts_ms: parts } }) => parts.json + parts.atlasJson)
    )
  );
  const solve = metrics.get("solve_ms");
  byId("rendered-costs").textContent =
    `Reading the campaign and atlas JSON took ${displayTime(zxJson)} in Ziran and ${displayTime(loveJson)} in LÖVE. ` +
    `Solving the level took ${displayTime(median(solve.zx))} in Ziran and ${displayTime(median(solve.love))} in LÖVE, including move handling and drawing.`;
  const current = byId("history-current");
  current.href = byId("raw").href;
  current.textContent = new Date(data.measured).toLocaleString("en-GB", {
    day: "numeric",
    month: "short",
    hour: "2-digit",
    minute: "2-digit",
    hourCycle: "h23",
    timeZone: "UTC"
  });
  byId("history-zx").textContent = seconds(times.zx);
  byId("history-love").textContent = seconds(times.love);
  byId("history-ratio").textContent = `${(times.love / times.zx).toFixed(2)}×`;
  byId("history-pairs").textContent = `${hits} / ${pairs}`;
  byId("history-excluding").textContent =
    `${(remaining[1] / remaining[0]).toFixed(2)}×`;
  byId("history-campaign-zx").textContent = seconds(campaignTimes[0]);
  byId("history-campaign-love").textContent = seconds(campaignTimes[1]);
  const zx = data.participants.zx;
  const { heap } = zx.execution;
  const artifact = data.artifacts.zx;
  const build = zx.revisions.ziran.dirty ? " · local SDK changes" : "";
  for (const [label, value] of [
    ["Game", `Shovey ${data.application.version} · Classic ${game.level}`],
    [
      "Validation",
      `${2 * pairs} matching runs · ${game.moves} moves · ${game.result_frames} result frames · identical save bytes`
    ],
    ["Ziran", `${format} with ahead-of-time compilation${build}`],
    [
      "Untimed replay",
      `${zx.execution.compiled.toLocaleString("en-US")} compiled calls · ${zx.execution.interpreted} interpreted calls`
    ],
    [
      `${format} build`,
      `${artifact.build_seconds.toFixed(1)} s for the production player · ${artifact.aot.bench_package_seconds.toFixed(1)} s to package the instrumented image. Both are outside the game timer.`
    ],
    [
      `${format} heap replay`,
      `${heap.allocated_objects.toLocaleString("en-US")} objects allocated · ${heap.collections} collections · ${displayTime(heap.gc_ns / 1e6)} total pause time · ${displayTime(heap.longest_gc_ns / 1e6)} longest pause`
    ],
    ["Stock player", `${version} · ${data.host.stock_lua}`],
    ["Shared services", stock.instrumentation],
    [
      "Save writes per run",
      `Ziran ${displayTime(writes[0])} · LÖVE ${displayTime(writes[1])} · median total across ${game.moves} moves`
    ],
    [
      "Disk synchronization",
      "Both players save the same checkpoint bytes. Stock LÖVE synchronizes individual file writes on Linux. Ziran closes each file and synchronizes on explicit flushes. Storage latency affects the full-game ratio."
    ],
    [
      "Time excluding move writes",
      `Ziran ${displayTime(remaining[0])} · LÖVE ${displayTime(remaining[1])} · each run’s write time subtracted before taking the median. The full game time includes these writes.`
    ],
    [
      "Machine",
      `${data.host.cpu} · Linux ${data.host.kernel} · ${data.host.save_filesystem}`
    ],
    ["Display", data.host.display]
  ]) {
    byId("machine").append(element("dt", label), element("dd", value));
  }
  result.hidden = graph.hidden = false;
}

function showApplication(data, reportHash) {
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
  showGameProfile(data, reportHash === archivedShovey ? "ZX04" : "ZX01");
  for (const metric of data.metrics) {
    const details = element("details");
    const summary = element("summary");
    const work = element("span", "", "work");
    work.append(
      element("span", metric.group || "Full application", "eyebrow"),
      element("strong", metric.id === "process_ms" ? "Game time" : metric.name)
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
  byId("game-link").textContent = `All ${data.metrics.length} measurements`;
  byId("game-link").hidden = false;
  byId("timeline-link").hidden = false;
  byId("history-link").hidden = false;
  byId("application-results").hidden = false;
  byId("status").hidden = true;
}

async function fetchReport(path, signal, id) {
  const response = await fetch(path, { cache: "no-cache", signal });
  if (!response.ok) {
    throw new Error(`HTTP ${response.status}`);
  }
  if (id !== "shovey" && id !== "cleverwasm") {
    return { data: await response.json() };
  }
  const bytes = await response.arrayBuffer();
  const hash = new Uint8Array(await crypto.subtle.digest("SHA-256", bytes));
  const reportHash = Array.from(hash, (byte) =>
    byte.toString(16).padStart(2, "0")
  ).join("");
  const data = JSON.parse(new TextDecoder().decode(bytes));
  if (id === "cleverwasm") {
    verifyCleverReport(data, reportHash);
    return { data, reportHash };
  }
  const diagnostic = await fetch(byId("phase-raw").href, { cache: "no-cache", signal });
  if (!diagnostic.ok) {
    throw new Error(`Campaign breakdown HTTP ${diagnostic.status}`);
  }
  return { data, phases: await diagnostic.json(), reportHash };
}

async function select(id, platform, kind) {
  request?.abort();
  request = new AbortController();
  const { signal } = request;
  selection = `${kind}/${id}/${platform}`;
  redrawWorkloadChart = () => {};
  byId("game-result").hidden = true;
  byId("game-details").open = false;
  byId("game-link").hidden = true;
  byId("timeline-link").hidden = true;
  byId("history-link").hidden = true;
  byId("campaign-link").hidden = true;
  byId("workload-statistics").hidden = kind === "applications";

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
  byId("suite").textContent = title;
  byId("intro").textContent = intro;
  byId("opponent").textContent = labels[key];
  byId("opponent").className = key;
  byId("result").querySelector('[value="error"]').textContent =
    key === "clever" ? "Unpaired" : "Failed checks";
  byId("other-faster").value = key;
  byId("other-faster").textContent = `${labels[key]} faster`;
  byId("raw").hidden = true;
  document.title =
    kind === "applications"
      ? "Ziran · Shovey full game benchmarks"
      : `Ziran vs ${labels[key]} benchmarks`;
  for (const name of ["score", "results", "application-results", "game-profile"]) {
    byId(name).hidden = true;
  }
  byId("platform-note").textContent = "";
  byId("status").textContent = "Loading measurements…";
  byId("status").hidden = false;
  for (const name of ["machine", "rows", "bundles", "application-metrics"]) {
    byId(name).replaceChildren();
  }
  byId("workload-search").value = "";
  byId("group").length = 1;
  for (const name of ["group", "result", "order"]) {
    byId(name).selectedIndex = 0;
  }
  try {
    const index = await manifest;
    if (signal.aborted) {
      return;
    }
    const platforms = index.suites[id].platforms;
    const windows = platforms.windows;
    const wine =
      windows?.status !== "measured" &&
      windows?.compatibility?.wine?.status === "measured";
    byId("platform").querySelector('[value="windows"]').textContent = wine
      ? "Windows · Wine"
      : index.platforms.windows;
    const execution = platform === "windows" && wine ? "wine" : "native";
    const record =
      execution === "wine" ? windows.compatibility.wine : platforms[platform];
    byId("love-command").textContent =
      `tests/benchmarks/love/run --platform ${platform}${platform === "android" ? " --serial DEVICE_ID" : ""}${execution === "wine" ? " --wine" : ""} --output /tmp/love-benchmarks-${platform}${execution === "wine" ? "-wine" : ""}.json`;
    const platformTitle =
      execution === "wine" ? "Windows · Wine on Linux" : index.platforms[platform];
    byId("platform-note").textContent = platformTitle;
    if (!record || record.status !== "measured") {
      byId("status").textContent =
        `${record?.status === "unsupported" ? "Not supported" : "Not measured"} on ${platformTitle}.`;
      return;
    }
    const path = record.report;
    const loaded = await fetchReport(path, signal, id);
    const { phases, reportHash, data } = loaded;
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
    if (id === "cleverwasm") {
      byId("suite").textContent =
        reportHash === archivedClever
          ? "Archived ZX04 AOT · cleverWASM JIT"
          : "ZX01 AOT · cleverWASM JIT";
    }
    byId("results-title").textContent = "Timings";
    byId("raw").href = path;
    byId("raw").hidden = false;
    byId("platform-note").textContent =
      `${platformTitle}${data.platform?.execution === "browser" ? " · Browser execution" : ""} · ${data.device || data.platform?.device || data.cpu || data.host?.cpu || "See run details below"}`;
    if (kind === "applications") {
      showCampaignPhases(data, phases, reportHash);
      showApplication(data, reportHash);
    } else {
      show(data, key);
    }
    if (location.hash === "#comparison-title") {
      byId("comparison-title").scrollIntoView();
    }
    if (
      location.hash === "#method" ||
      (kind === "applications" && location.hash === "#game-details")
    ) {
      const section = byId(location.hash.slice(1));
      section.open = true;
      section.scrollIntoView();
    } else if (
      kind === "applications" &&
      ["#game-timeline", "#game-campaign", "#game-history"].includes(location.hash)
    ) {
      byId(location.hash.slice(1)).scrollIntoView();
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
  if (["execution", "tier", "report"].some((key) => url.searchParams.has(key))) {
    url.searchParams.delete("tier");
    url.searchParams.delete("execution");
    url.searchParams.delete("report");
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
    if (selection !== `${kind}/${id}/${platform}`) {
      select(id, platform, kind);
    }
  } catch (error) {
    byId("status").hidden = false;
    byId("status").textContent = `Could not load benchmark selection. ${error.message}`;
  }
}

function navigate(change) {
  const url = new URL(location.href);
  url.searchParams.delete("report");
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
for (const id of ["method", "game-details"]) {
  document.querySelector(`a[href="#${id}"]`).onclick = () => {
    byId(id).open = true;
  };
}
window.addEventListener("resize", () => {
  if (!byId("results").hidden) {
    redrawWorkloadChart();
  }
});
window.addEventListener("popstate", fromLocation);
fromLocation();

// ---------------------------------------------------- GUI applications ----
// The section renders every published GUI run from assets/gui-benchmarks.json,
// which scripts/site_gui.py generates from the committed suite snapshots.

const GUI_SLOTS = ["counter", "account-forms", "diary", "practice", "breeze"];

function guiMs(value) {
  if (value === null || value === undefined) {
    return "—";
  }
  const digits = value >= 100 ? 1 : value >= 10 ? 2 : 3;
  return `${value.toFixed(digits)} ms`;
}

function guiMiB(value) {
  if (value === null || value === undefined) {
    return "—";
  }
  return `${(value / 1048576).toFixed(2)} MiB`;
}

function guiSha(sha) {
  return sha ? sha.slice(0, 12) : "—";
}

function guiRunDate(iso) {
  const date = new Date(iso);
  return Number.isNaN(date.getTime())
    ? iso
    : date.toLocaleString(undefined, {
        year: "numeric",
        month: "short",
        day: "numeric"
      });
}

function guiTableCell(values) {
  const cell = element("td");
  const parts = (values || []).filter((value) => value !== null && value !== undefined);
  if (!parts.length) {
    cell.append(element("span", "—", "muted"));
    return cell;
  }
  cell.append(element("span", parts.join(" · ")));
  return cell;
}

function guiRow(label, cells) {
  const tr = element("tr");
  const th = element("th", label);
  th.scope = "row";
  tr.append(th, ...cells);
  return tr;
}

function guiMetricRows(app) {
  const current = app.native?.current;
  const baseline = app.native?.baseline;
  const web = app.web;
  const rows = [];
  const cold = (entry) =>
    entry?.cold_start_ms?.median == null ? null : guiMs(entry.cold_start_ms.median);
  rows.push(
    guiRow("Cold start · first frame", [
      guiTableCell([cold(current)]),
      guiTableCell([cold(baseline)]),
      guiTableCell([
        web?.cold_start_first_frame_ms?.median == null
          ? null
          : guiMs(web.cold_start_first_frame_ms.median)
      ])
    ])
  );
  const framesCell = (frames) => {
    const cell = guiTableCell(
      frames ? [frames.p50_ms, frames.p90_ms, frames.p99_ms].map(guiMs) : null
    );
    if (frames?.count) {
      cell.append(element("span", ` (n = ${frames.count})`, "muted"));
    }
    return cell;
  };
  rows.push(
    guiRow("Steady frames p50 · p90 · p99", [
      framesCell(current?.frames),
      framesCell(baseline?.frames),
      framesCell(web?.frames)
    ])
  );
  const latencyRow = (label, pick) =>
    rows.push(
      guiRow(label, [
        guiTableCell([pick(current)]),
        guiTableCell([pick(baseline)]),
        guiTableCell([pick(web)])
      ])
    );
  const latency = (entry, key) =>
    entry?.[`${key}_latency_ms`] == null ? null : guiMs(entry[`${key}_latency_ms`]);
  latencyRow("Click input-to-frame", (entry) => latency(entry, "click"));
  latencyRow("Typing input-to-frame", (entry) => latency(entry, "typing"));
  latencyRow("Scroll input-to-frame", (entry) => latency(entry, "scroll"));
  latencyRow("CPU per frame", (entry) =>
    entry?.cpu_ms_per_frame == null ? null : guiMs(entry.cpu_ms_per_frame)
  );
  const bytesRow = (label, key, scale) =>
    rows.push(
      guiRow(label, [
        guiTableCell([current?.[key] == null ? null : guiMiB(current[key] * scale)]),
        guiTableCell([baseline?.[key] == null ? null : guiMiB(baseline[key] * scale)]),
        guiTableCell([web?.[key] == null ? null : guiMiB(web[key] * scale)])
      ])
    );
  bytesRow("Peak RSS", "peak_rss_kib", 1024);
  bytesRow("Image size", "image_bytes", 1);
  const phases = [
    ["scroll", "Scroll phase p50 · p90"],
    ["typing", "Typing phase p50 · p90"],
    ["animation", "Animation phase p50 · p90"],
    ["start-idle", "Start idle p50 · p90"]
  ];
  for (const [key, label] of phases) {
    const cellFor = (entry) => {
      const stats = entry?.[`${key}_frames`];
      if (!stats) {
        return guiTableCell(null);
      }
      const cell = guiTableCell([stats.p50_ms, stats.p90_ms].map(guiMs));
      cell.append(element("span", ` (n = ${stats.frames})`, "muted"));
      return cell;
    };
    if (
      current?.[`${key}_frames`] ||
      baseline?.[`${key}_frames`] ||
      web?.[`${key}_frames`]
    ) {
      rows.push(guiRow(label, [cellFor(current), cellFor(baseline), cellFor(web)]));
    }
  }
  return rows;
}

function guiSessionNote(entry, variant) {
  if (!entry) {
    return "—";
  }
  const bits = [];
  if (entry.sessions !== undefined) {
    bits.push(`${entry.sessions} ${variant === "web" ? "visits" : "sessions"}`);
  }
  return bits.join(", ") || "—";
}

function guiAppSection(meta, run, allRuns) {
  const app = run.apps?.[meta.id] || { native: {}, failures: [] };
  const wrap = element("section", "", "gui-app");
  wrap.append(element("h3", meta?.title || app.id));
  if (meta?.description) {
    wrap.append(element("p", meta.description, "muted"));
  }
  const table = element("table");
  const thead = element("thead");
  const head = element("tr");
  for (const label of [
    "Measurement",
    "Native · current",
    `Native · baseline ${guiSha(run.baseline_commit)}`,
    "Web · Chromium"
  ]) {
    const th = element("th", label);
    th.scope = "col";
    head.append(th);
  }
  thead.append(head);
  const tbody = element("tbody");
  tbody.append(...guiMetricRows(app));
  table.append(thead, tbody);
  const scroll = element("div", "", "table-wrap");
  scroll.append(table);
  wrap.append(scroll);
  const counts = element("p", "", "muted gui-counts");
  counts.append(
    `Native current: ${guiSessionNote(app.native?.current, "native")} · baseline: ${guiSessionNote(
      app.native?.baseline,
      "native"
    )} · web: ${guiSessionNote(app.web, "web")}`
  );
  wrap.append(counts);
  const failures = [
    ...(run.failures || []).filter((failure) => failure.app === meta.id),
    ...(app.failures || [])
  ];
  if (failures.length) {
    const details = element("details", "", "gui-failures");
    details.append(
      element(
        "summary",
        `${failures.length} failed ${failures.length === 1 ? "step" : "steps"} in this run`
      )
    );
    const list = element("ul");
    for (const failure of failures) {
      const item = element("li");
      const scope = [
        failure.variant,
        failure.session ? `session ${failure.session}` : ""
      ]
        .filter(Boolean)
        .join(", ");
      item.append(`${failure.step}${scope ? ` (${scope})` : ""}: `);
      item.append(element("code", String(failure.reason || "no reason recorded")));
      list.append(item);
    }
    details.append(list);
    wrap.append(details);
  }
  if (allRuns.length > 1) {
    const history = allRuns.slice(0, -1);
    const details = element("details", "", "gui-history");
    details.append(element("summary", "Earlier runs"));
    for (const past of history) {
      const pastApp = past.apps?.[meta.id];
      const pastFailures = [
        ...(past.failures || []).filter((failure) => failure.app === meta.id),
        ...(pastApp?.failures || [])
      ];
      const item = element("p");
      item.append(
        element(
          "strong",
          `${guiRunDate(past.measured)} · commit ${guiSha(past.commit)}`
        )
      );
      item.append(` — ${guiSessionNote(pastApp?.native?.current, "native")}`);
      if (pastFailures.length) {
        const list = element("ul");
        for (const failure of pastFailures) {
          const entry = element("li");
          const scope = [
            failure.variant,
            failure.session ? `session ${failure.session}` : ""
          ]
            .filter(Boolean)
            .join(", ");
          entry.append(`${failure.step}${scope ? ` (${scope})` : ""}: `);
          entry.append(element("code", String(failure.reason || "no reason recorded")));
          list.append(entry);
        }
        item.append(list);
      } else {
        item.append(" · no failures");
      }
      details.append(item);
    }
    wrap.append(details);
  }
  return wrap;
}

function guiNiceMax(value) {
  if (!Number.isFinite(value) || value <= 0) {
    return 1;
  }
  const power = 10 ** Math.floor(Math.log10(value));
  for (const step of [1, 2, 5, 10]) {
    if (step * power >= value) {
      return step * power;
    }
  }
  return 10 * power;
}

function guiChart(runs, read, caption) {
  const margin = { l: 58, r: 14, t: 10, b: 26 };
  const width = 760;
  const height = 230;
  const innerW = width - margin.l - margin.r;
  const innerH = height - margin.t - margin.b;
  const xs = runs.map((_, index) =>
    runs.length === 1
      ? margin.l + innerW / 2
      : margin.l + (innerW * index) / (runs.length - 1)
  );
  const values = read.flatMap((cell) => cell.values).filter((v) => v !== null);
  const max = guiNiceMax(Math.max(...values, 0) * 1.06);
  const y = (value) => margin.t + innerH * (1 - value / max);
  const svg = svgNode("svg", {
    viewBox: `0 0 ${width} ${height}`,
    role: "img",
    "aria-label": caption,
    tabindex: 0,
    class: "gui-plot"
  });
  for (let tick = 0; tick <= 4; tick += 1) {
    const value = (max * tick) / 4;
    const ly = y(value);
    svg.append(
      svgNode("line", {
        x1: margin.l,
        x2: margin.l + innerW,
        y1: ly,
        y2: ly,
        class: "chart-axis"
      })
    );
    const label = svgNode(
      "text",
      { x: margin.l - 8, y: ly + 4, "text-anchor": "end", class: "gui-tick" },
      `${Math.round(value)}`
    );
    svg.append(label);
  }
  const labelAt = (index) => {
    const date = new Date(runs[index].measured);
    const text = Number.isNaN(date.getTime())
      ? `Run ${index + 1}`
      : date.toLocaleDateString(undefined, { month: "short", day: "numeric" });
    return svgNode(
      "text",
      { x: xs[index], y: height - 8, "text-anchor": "middle", class: "gui-tick" },
      text
    );
  };
  for (let index = 0; index < runs.length; index += 1) {
    svg.append(labelAt(index));
  }
  GUI_SLOTS.forEach((appId, slot) => {
    const seriesClass = `gui-s${slot + 1}`;
    let start = null;
    const flush = (end) => {
      if (start === null) {
        return;
      }
      const points = [];
      for (let i = start; i <= end; i += 1) {
        points.push(`${xs[i]},${y(read[i].values[slot])}`);
      }
      if (points.length > 1) {
        svg.append(
          svgNode("polyline", {
            points: points.join(" "),
            class: `gui-line ${seriesClass}`
          })
        );
      }
      start = null;
    };
    for (let i = 0; i < runs.length; i += 1) {
      const value = read[i].values[slot];
      if (value === null) {
        flush(i - 1);
      } else {
        if (start === null) {
          start = i;
        }
        flush(i);
      }
    }
    flush(runs.length - 1);
    for (let i = 0; i < runs.length; i += 1) {
      const value = read[i].values[slot];
      if (value === null) {
        continue;
      }
      const dot = svgNode("circle", {
        cx: xs[i],
        cy: y(value),
        r: 4.5,
        class: `gui-dot ${seriesClass}`
      });
      dot.append(svgNode("title", {}, `${read[i].names[slot]}: ${guiMs(value)}`));
      svg.append(dot);
    }
  });
  const crosshair = svgNode("line", {
    y1: margin.t,
    y2: height - margin.b,
    class: "gui-crosshair",
    "aria-hidden": "true"
  });
  crosshair.setAttribute("visibility", "hidden");
  svg.append(crosshair);

  const wrap = element("figure", "", "gui-chart");
  const captionNode = element("figcaption", caption);
  const holder = element("div", "", "gui-chart-wrap");
  holder.append(svg);
  const tooltip = element("div", "", "gui-tooltip");
  tooltip.hidden = true;
  holder.append(tooltip);
  wrap.append(captionNode, holder);

  let index = null;
  const show = (i) => {
    index = i;
    crosshair.setAttribute("x1", xs[i]);
    crosshair.setAttribute("x2", xs[i]);
    crosshair.setAttribute("visibility", "visible");
    tooltip.replaceChildren();
    const head = element("p", "", "gui-tooltip-date");
    head.textContent = guiRunDate(runs[i].measured);
    tooltip.append(head);
    const list = element("ul");
    GUI_SLOTS.forEach((appId, slot) => {
      const value = read[i].values[slot];
      const item = element("li");
      const key = element("span", "", `gui-key gui-s${slot + 1}`);
      key.setAttribute("aria-hidden", "true");
      item.append(key);
      item.append(
        element("strong", value === null ? "—" : guiMs(value)),
        ` ${read[i].names[slot]}`
      );
      list.append(item);
    });
    tooltip.append(list);
    tooltip.hidden = false;
    const left = Math.min(Math.max(xs[i], 90), width - 130);
    tooltip.style.left = `${(left / width) * 100}%`;
  };
  const hide = () => {
    index = null;
    crosshair.setAttribute("visibility", "hidden");
    tooltip.hidden = true;
  };
  svg.addEventListener("pointermove", (event) => {
    const bounds = svg.getBoundingClientRect();
    const px = ((event.clientX - bounds.left) / bounds.width) * width;
    let best = 0;
    for (let i = 1; i < xs.length; i += 1) {
      if (Math.abs(xs[i] - px) < Math.abs(xs[best] - px)) {
        best = i;
      }
    }
    show(best);
  });
  svg.addEventListener("pointerleave", hide);
  svg.addEventListener("keydown", (event) => {
    if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
      event.preventDefault();
      const next =
        event.key === "ArrowLeft" ? (index ?? runs.length) - 1 : (index ?? -1) + 1;
      if (next >= 0 && next < runs.length) {
        show(next);
      } else {
        hide();
      }
    } else if (event.key === "Escape") {
      hide();
    }
  });
  svg.addEventListener("blur", hide);
  return wrap;
}

async function guiLoad() {
  const status = byId("gui-status");
  let data;
  try {
    const response = await fetch("assets/gui-benchmarks.json", { cache: "no-cache" });
    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }
    data = await response.json();
    if (data.schema !== 1 || !Array.isArray(data.runs)) {
      throw new Error("Invalid GUI benchmark data");
    }
  } catch (error) {
    status.textContent = `Could not load GUI measurements. ${error.message}`;
    return;
  }
  if (!data.runs.length) {
    status.textContent = "No published GUI runs yet.";
    return;
  }
  status.hidden = true;
  const metas = Object.fromEntries((data.apps || []).map((meta) => [meta.id, meta]));
  const names = GUI_SLOTS.map((id) => metas[id]?.title || id);

  const timeline = byId("gui-timeline");
  timeline.hidden = false;
  const runsBody = byId("gui-runs");
  const rows = [...data.runs].reverse().map((run) => {
    const tr = element("tr");
    const th = element("th", guiRunDate(run.measured));
    th.scope = "row";
    const commit = element("td");
    commit.append(guiSha(run.commit));
    if (run.baseline_commit) {
      commit.append(
        element("span", ` vs baseline ${guiSha(run.baseline_commit)}`, "muted")
      );
    }
    const appCount = Object.keys(run.apps || {}).length;
    const measured = element("td", `${appCount} apps`);
    const appFailures =
      (run.failures || []).length +
      Object.values(run.apps || {}).reduce(
        (sum, app) => sum + (app.failures || []).length,
        0
      );
    const failuresCell = element("td", String(appFailures));
    if (appFailures) {
      failuresCell.append(element("span", " — listed per app below", "muted"));
    }
    const notes = element("td", run.summary || "", "muted");
    tr.append(th, commit, measured, failuresCell, notes);
    return tr;
  });
  runsBody.replaceChildren(...rows);

  const charts = byId("gui-charts");
  const coldRead = data.runs.map((run) => ({
    values: GUI_SLOTS.map((id) => {
      const median = run.apps?.[id]?.native?.current?.cold_start_ms?.median;
      return median == null ? null : median;
    }),
    names
  }));
  const frameRead = data.runs.map((run) => ({
    values: GUI_SLOTS.map((id) => {
      const p50 = run.apps?.[id]?.native?.current?.frames?.p50_ms;
      return p50 == null ? null : p50;
    }),
    names
  }));
  const legend = element("p", "", "gui-legend");
  GUI_SLOTS.forEach((id, slot) => {
    const item = element("span", "", "gui-legend-item");
    const key = element("span", "", `gui-key gui-s${slot + 1}`);
    key.setAttribute("aria-hidden", "true");
    item.append(key, ` ${names[slot]}`);
    legend.append(item);
  });
  charts.append(
    legend,
    guiChart(
      data.runs,
      coldRead,
      "Cold start to first frame · native current · median per run"
    ),
    guiChart(
      data.runs,
      frameRead,
      "Steady frame interval p50 · native current · median per run"
    )
  );

  const appsHolder = byId("gui-apps");
  const sections = [];
  for (const meta of data.apps || []) {
    if (!data.runs.at(-1).apps?.[meta.id]) {
      continue;
    }
    sections.push(guiAppSection(meta, data.runs.at(-1), data.runs));
  }
  appsHolder.replaceChildren(...sections);
}

guiLoad();
