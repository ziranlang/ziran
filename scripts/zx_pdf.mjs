// Render the ZX01 print page to A4 PDF with page numbers.
//   node scripts/zx_pdf.mjs <print.html> <out.pdf>
// Chromium is taken from $CHROME, defaulting to /usr/bin/chromium.
import { resolve } from 'node:path';
import { chromium } from 'playwright-core';

const [source, destination] = process.argv.slice(2);
if (!source || !destination) {
  console.error('usage: node scripts/zx_pdf.mjs <print.html> <out.pdf>');
  process.exit(2);
}
const executablePath = process.env.CHROME || '/usr/bin/chromium';
const browser = await chromium.launch({ executablePath });
try {
  const page = await browser.newPage();
  await page.goto(`file://${resolve(source)}`, { waitUntil: 'networkidle' });
  await page.pdf({
    path: resolve(destination),
    format: 'A4',
    printBackground: true,
    displayHeaderFooter: true,
    headerTemplate: '<div></div>',
    footerTemplate:
      '<div style="width:100%;text-align:center;font:8px Helvetica,Arial,sans-serif;' +
      'color:#5b6b62;"><span class="pageNumber"></span> / <span class="totalPages"></span></div>',
    margin: { top: '14mm', bottom: '16mm', left: '14mm', right: '14mm' },
  });
} finally {
  await browser.close();
}
