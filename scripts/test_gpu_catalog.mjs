// Exercise the proposed UI against the saved shards without rewriting any reports.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import os from "node:os";
import { chromium } from "playwright-core";

const pages = JSON.parse(
  execFileSync(
    "python3",
    [
      "-c",
      String.raw`
import json, sys
sys.path.insert(0, 'scripts')
import site_coverage as site
from string import Template
snapshot = site.read_snapshot('javascript')
suite = snapshot['javascript']
measured = snapshot['measurements']['javascript']
saved = (site.SITE / 'coverage/javascript.html').read_text()
manifest = json.loads(saved.split('id="snapshot-data">', 1)[1].split('</script>', 1)[0])
manifest['groups'] = site.evidence_ui.groups('javascript', suite, measured)
template = Template((site.ROOT / 'scripts/coverage.html').read_text())
def page(content, head='', data=''):
    return template.substitute(content=content, catalog_head=head, snapshot=data, assets='/assets',
                               path='', title='', description='', header=site.site_header('/coverage/javascript' if data else '/coverage'), navigation_html='')
print(json.dumps({
    '/coverage': page(site.catalog_page({**site.saved_cards(), **site.gpu_cards(suite)}), site.CATALOG_STYLES),
    '/coverage/javascript': page(site.explorer('javascript', suite, measured),
        data='<script type="application/json" id="snapshot-data">' + json.dumps(manifest).replace('<', r'\u003c') + '</script>')
}))`
    ],
    { maxBuffer: 16 * 1024 * 1024 }
  )
);
const root = process.cwd();
const env = { ...process.env };
// Chromium creates Unix domain sockets under TMPDIR on Linux.
if (process.platform === "linux" && Buffer.byteLength(os.tmpdir()) > 55) {
  process.chdir(os.tmpdir());
  env.TMPDIR = `/proc/${process.pid}/cwd`;
}
const browser = await chromium.launch({
  env,
  executablePath: process.env.CHROME || "/usr/bin/chromium"
});
try {
  for (const [width, key] of [
    [390, "webgpu"],
    [1440, "webgl"]
  ]) {
    const page = await browser.newPage({ viewport: { width, height: 850 } });
    const errors = [];
    page.on("pageerror", (error) => errors.push(error.stack));
    await page.route("**/*", (route) => {
      const url = new URL(route.request().url());
      if (url.origin !== "http://127.0.0.1") {
        return route.abort();
      }
      const path = url.pathname;
      return pages[path]
        ? route.fulfill({ body: pages[path], contentType: "text/html" })
        : route.fulfill({ path: `${root}/site${path}` });
    });
    await page.goto("http://127.0.0.1/coverage");
    await page.locator('.chip[data-category="GPU"]').click();
    assert.equal(await page.locator(".catalog-card:visible").count(), 2);
    const card = page.locator(`#${key}-card`);
    const counts = await card.locator("strong").allTextContents();
    const total = counts.reduce((sum, n) => sum + Number(n.replaceAll(",", "")), 0);
    await card.getByText("Details").click();
    await page.locator("#javascript-table tbody tr").first().waitFor();
    assert.equal(await page.locator("#javascript-depth").inputValue(), key);
    assert.ok(
      (await page.locator("#javascript-count").textContent()).startsWith(`${total} /`)
    );
    await page.locator("#javascript-outcome").selectOption("zx:pass");
    assert.equal(new URL(page.url()).searchParams.get("depth"), key);
    assert.equal(new URL(page.url()).searchParams.get("outcome"), "zx:pass");
    assert.deepEqual(errors, []);
    console.log(width, key, counts);
    await page.close();
  }
} finally {
  await browser.close();
}
