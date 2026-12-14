// Give each live app a first paint before its engine and document arrive.
// The web renderer replaces the body contents on its first mounted view.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";

const workbook = {
  name: "Kryon Workbook",
  title: "Kryon Workbook – Online Spreadsheet Editor",
  description:
    "Open ODS, CSV and Gnumeric files in your browser with Kryon Workbook. Use formulas, format cells, organize sheet tabs and save your work locally.",
  url: "https://kryonlabs.com/live/workbook/",
  imageAlt: "Kryon Workbook and the Kryon dragon with a spreadsheet and bar chart"
};

function workbookHead() {
  const { name, title, description, url, imageAlt } = workbook;
  const image = new URL("preview.jpg", url).href;
  const schema = {
    "@context": "https://schema.org",
    "@type": "WebApplication",
    name,
    url,
    description,
    image,
    applicationCategory: "BusinessApplication",
    operatingSystem: "Any",
    browserRequirements: "Requires JavaScript and WebAssembly",
    isAccessibleForFree: true,
    inLanguage: "en"
  };
  return `<title>${title}</title>
  <meta name="description" content="${description}">
  <link rel="canonical" href="${url}">
  <link rel="icon" href="/favicon-32.png?v=jade" type="image/png" sizes="32x32">
  <link rel="apple-touch-icon" href="/apple-touch-icon.png?v=jade">
  <meta property="og:type" content="website">
  <meta property="og:site_name" content="Kryon">
  <meta property="og:url" content="${url}">
  <meta property="og:title" content="${title}">
  <meta property="og:description" content="${description}">
  <meta property="og:image" content="${image}">
  <meta property="og:image:type" content="image/jpeg">
  <meta property="og:image:width" content="1200">
  <meta property="og:image:height" content="630">
  <meta property="og:image:alt" content="${imageAlt}">
  <meta name="twitter:card" content="summary_large_image">
  <meta name="twitter:title" content="${title}">
  <meta name="twitter:description" content="${description}">
  <meta name="twitter:image" content="${image}">
  <meta name="twitter:image:alt" content="${imageAlt}">
  <script type="application/ld+json">${JSON.stringify(schema)}</script>`;
}

const workbookIntro = `  <noscript>
    <style>#kryon-start { display: none; } main { padding: 2rem; max-width: 38rem; }</style>
    <main>
      <h1>${workbook.name}</h1>
      <p>${workbook.description}</p>
      <p>Enable JavaScript in a browser with WebAssembly support to open the spreadsheet editor.</p>
    </main>
  </noscript>
`;

const template = readFileSync(new URL("./live.html.in", import.meta.url), "utf8");
for (const name of ["Explorer", "Kanban", "Workbook"]) {
  const dir = new URL(`../live/${name.toLowerCase()}/`, import.meta.url);
  const digest = (file, encoding) =>
    createHash("sha256")
      .update(readFileSync(new URL(file, dir)))
      .digest(encoding);
  // The CDN caches JavaScript longer than the ZX file whose integrity it checks.
  const version = digest("index.js", "hex").slice(0, 16);
  const html = template
    .replace(
      "{{head}}",
      name === "Workbook" ? workbookHead() : `<title>Kryon ${name}</title>`
    )
    .replace("{{intro}}", name === "Workbook" ? workbookIntro : "")
    .replaceAll("{{app}}", name)
    .replaceAll("{{version}}", version)
    .replaceAll("{{integrity}}", "sha256-" + digest("index-web.zx", "base64"));
  writeFileSync(new URL("index.html", dir), html);
}
