// Uploads one coverage report to the Gitea generic package registry.
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";

const registry = "https://git.waozi.xyz";
const owner = "ziran";
// The registry host's firewall rejects non-browser user agents.
const userAgent =
  "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36";

type Report = { commit: string; generated_at: string };
type Index = { format: 1; reports: { commit: string; generated_at: string }[] };

function token() {
  if (process.env.ZIRAN_GITEA_TOKEN) {
    return process.env.ZIRAN_GITEA_TOKEN;
  }
  const base = process.env.XDG_CONFIG_HOME || path.join(os.homedir(), ".config");
  const file = path.join(base, "ziran", "package-token");
  const value = fs.existsSync(file) ? fs.readFileSync(file, "utf8").trim() : "";
  if (!value) {
    throw Error(`No package token: set ZIRAN_GITEA_TOKEN or write ${file}`);
  }
  return value;
}

export function reportUrl(commit: string) {
  return `${registry}/api/packages/${owner}/generic/coverage/${commit}/report.json`;
}

export function indexUrl(generation: number) {
  return `${registry}/api/packages/${owner}/generic/coverage-index/${generation}/index.json`;
}

async function get(url: string, secret: string) {
  // Private packages authorize reads like writes; transient failures retry.
  for (let attempt = 0; attempt < 3; attempt++) {
    const response = await fetch(url, {
      headers: { "User-Agent": userAgent, Authorization: "token " + secret }
    });
    if (response.status === 404) {
      return undefined;
    }
    if ([408, 429, 500, 502, 503, 504].includes(response.status) && attempt < 2) {
      await new Promise((resolve) => setTimeout(resolve, 1000 * 2 ** attempt));
      continue;
    }
    if (!response.ok) {
      throw Error(`GET ${url}: HTTP ${response.status}`);
    }
    return Buffer.from(await response.arrayBuffer());
  }
  throw Error(`GET ${url}: kept failing transiently`);
}

// Generic package files are immutable: identical bytes count as published.
async function put(url: string, body: Buffer, secret: string) {
  const response = await fetch(url, {
    method: "PUT",
    headers: {
      "User-Agent": userAgent,
      Authorization: "token " + secret,
      "Content-Type": "application/json"
    },
    body: new Uint8Array(body)
  });
  if (response.ok) {
    return true;
  }
  if (response.status === 409) {
    const existing = await get(url, secret);
    if (existing?.equals(body)) {
      return true;
    }
    return false;
  }
  throw Error(`PUT ${url}: HTTP ${response.status}`);
}

// A newer measurement of the same commit replaces the older report.
async function remove(url: string, secret: string) {
  const response = await fetch(url, {
    method: "DELETE",
    headers: { "User-Agent": userAgent, Authorization: "token " + secret }
  });
  if (!response.ok) {
    throw Error(`DELETE ${url}: HTTP ${response.status}`);
  }
}

async function latestIndex() {
  const secret = token();
  let generation = 0;
  let index: Index = { format: 1, reports: [] };
  for (;;) {
    const bytes = await get(indexUrl(generation + 1), secret);
    if (!bytes) {
      return { generation, index };
    }
    generation++;
    index = JSON.parse(bytes.toString("utf8"));
  }
}

export async function publish(report: Report, text: string) {
  if (text !== JSON.stringify(report, null, 2) + "\n") {
    throw Error("Report payload mismatch");
  }
  execFileSync(
    "python3",
    [
      "-c",
      "import json, sys; from site_reports import validate_publication; validate_publication(json.load(sys.stdin))"
    ],
    {
      cwd: new URL("../../website/scripts/", import.meta.url),
      input: text
    }
  );
  const secret = token();
  const url = reportUrl(report.commit);
  if (!(await put(url, Buffer.from(text), secret))) {
    const previous = await get(url, secret);
    if (
      !previous ||
      !(
        Date.parse(JSON.parse(previous.toString("utf8")).generated_at) <
        Date.parse(report.generated_at)
      )
    ) {
      throw Error("Cannot replace a newer or conflicting measurement");
    }
    await remove(url, secret);
    if (!(await put(url, Buffer.from(text), secret))) {
      throw Error(`Cannot replace the report for ${report.commit}`);
    }
  }
  for (let attempt = 0; attempt < 3; attempt++) {
    const { generation, index } = await latestIndex();
    const next: Index = {
      format: 1,
      reports: [
        { commit: report.commit, generated_at: report.generated_at },
        ...index.reports.filter((entry) => entry.commit !== report.commit)
      ]
    };
    const target = indexUrl(generation + 1);
    if (await put(target, Buffer.from(JSON.stringify(next, null, 2) + "\n"), secret)) {
      return { report: url, index: target };
    }
  }
  throw Error("Another publisher kept claiming the next coverage index generation");
}
