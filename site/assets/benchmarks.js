"use strict";

const byId = (id) => document.getElementById(id);
const platforms = ["zx", "love"];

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

function compare(row, data) {
  const times = {};
  const problems = [];
  for (const platform of platforms) {
    const batches = row[platform];
    if (batches.length !== data.pairs) {
      throw new Error("Missing pairs");
    }
    const samples = [];
    for (const batch of batches) {
      if (batch.error) {
        problems.push(`.${platform} — ${batch.error}`);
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
      times[platform] = median(samples);
    }
  }
  if (problems.length) {
    return { ...row, times, problems: [...new Set(problems)], result: "error" };
  }
  const ratio = times.zx / times.love;
  const result = ratio < 1 ? "zx" : ratio > 1 ? "love" : "tie";
  const leads = row.zx.map((batch, i) =>
    Math.sign(median(batch.ms) - median(row.love[i].ms))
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

function workload(row) {
  const details = element("details");
  const summary = element("summary");
  const work = element("span", "", "work");
  work.append(
    element("span", row.group, "eyebrow"),
    element("strong", row.name),
    element("small", row.work)
  );
  const times = element("span", "", "times");
  for (const platform of platforms) {
    const bar = element("span", "", `bar ${platform}`);
    const track = element("i");
    track.setAttribute("aria-hidden", "true");
    if (!row.problems) {
      const line = element("b");
      line.style.width = `${(100 * row.times[platform]) / Math.max(row.times.zx, row.times.love)}%`;
      track.append(line);
    }
    bar.append(
      element("span", `.${platform}`),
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
    verdict.append(element("strong", "Equal medians"));
  } else {
    const factor = Math.max(row.ratio, 1 / row.ratio);
    const difference = factor < 1.005 ? "<0.5% faster" : `${factor.toFixed(2)}× faster`;
    verdict.append(element("strong", `.${row.result} ${difference}`, row.result));
  }
  if (row.mixed) {
    verdict.append(element("small", "Lead changed across runs"));
  }
  summary.append(work, times, verdict);
  const breakdown = element("div", "", "breakdown");
  for (const message of row.problems || []) {
    breakdown.append(element("p", message));
  }
  for (const platform of platforms) {
    const medians = row[platform].map((batch) =>
      batch.error ? "Failed" : displayTime(median(batch.ms))
    );
    const line = element("p");
    line.append(
      element("strong", `.${platform} run medians`, platform),
      ` · ${medians.join(" · ")}`
    );
    breakdown.append(line);
  }
  details.append(summary, breakdown);
  return details;
}

function show(data) {
  const rows = data.workloads.map((row) => compare(row, data));
  if (!rows.length || data.pairs !== 4 || data.samples !== 5 || data.warmups !== 2) {
    throw new Error("Unexpected benchmark design");
  }
  const count = (result) => rows.filter((row) => row.result === result).length;
  for (const platform of platforms) {
    byId(`${platform}-total`).textContent = `.${platform} ${count(platform)}`;
  }
  for (const result of ["zx", "tie", "error", "love"]) {
    for (let i = 0; i < count(result); i++) {
      byId("strip").append(element("span", "", result));
    }
  }
  const mixed = rows.filter((row) => row.mixed).length;
  byId("summary").textContent =
    `${rows.length} workloads · ${count("error")} failed · ${count("tie")} tied · ${mixed} changed lead between runs`;
  byId("run-date").textContent = `Measured ${new Date(data.measured).toUTCString()}`;
  const revision = (repo) =>
    `${repo.base.slice(0, 12)}${repo.modified ? " + local changes" : ""}`;
  for (const [label, value] of [
    ["Host", `${data.cpu} · ${data.system}`],
    [
      "Stock LÖVE",
      `${data.runtimes.love.version.slice(0, 3).join(".")} · ${data.runtimes.love.engine[0]} · ${data.runtimes.love.renderer.slice(0, 2).join(" ")}`
    ],
    [
      "Ziran",
      `${revision(data.ziran)} · LÖVE module ${revision(data.module)} · ${data.runtimes.zx.renderer[1]}`
    ],
    ["Renderer", data.runtimes.zx.renderer[3]],
    ["Save volume", `${data.filesystem} · no explicit disk sync`],
    ["Lua SHA-256", data.sha256["main.lua"]]
  ]) {
    byId("machine").append(element("dt", label), element("dd", value));
  }

  for (const group of new Set(rows.map((row) => row.group))) {
    byId("group").add(new Option(group, group));
  }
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
    byId("rows").replaceChildren(...selected.map(workload));
    byId("count").textContent = selected.length
      ? `${selected.length} of ${rows.length} workloads`
      : "No matching workloads";
  }
  for (const id of ["group", "result", "order"]) {
    byId(id).addEventListener("change", filter);
  }
  filter();
  byId("score").hidden = false;
  byId("results").hidden = false;
  byId("status").hidden = true;
}

fetch(byId("raw").href, { cache: "no-cache" })
  .then((response) => {
    if (!response.ok) {
      throw new Error(`HTTP ${response.status}`);
    }
    return response.json();
  })
  .then(show)
  .catch((error) => {
    byId("status").textContent =
      `Could not display the saved measurements. ${error.message}`;
  });
