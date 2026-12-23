// Generate the public app pages and their discovery links from the same URLs.
import { createHash } from "node:crypto";
import { readFileSync, writeFileSync } from "node:fs";

const site = new URL("../", import.meta.url);
const origin = "https://kryonlabs.com";
const apps = [
  {
    name: "Explorer",
    path: "/live/explorer/",
    title: "Kryon Explorer – Tabbed File Manager Demo",
    description:
      "Try Kryon Explorer in your browser. Browse sample files in tabs, compare folders side by side, preview files and switch between three views.",
    imageAlt: "Kryon Explorer and the Kryon dragon with a file folder",
    category: "UtilitiesApplication"
  },
  {
    name: "Kanban",
    path: "/live/kanban/",
    title: "Kryon Kanban – Interactive Project Board",
    description:
      "Try a Kanban board in your browser. Move tasks between columns, track checklists and due dates, and filter cards by project, assignee or tag.",
    imageAlt: "Kryon Kanban and the Kryon dragon with a three-column task board",
    category: "BusinessApplication"
  },
  {
    name: "Workbook",
    path: "/live/workbook/",
    title: "Kryon Workbook – Online Spreadsheet Editor",
    description:
      "Open ODS, CSV and Gnumeric files in your browser with Kryon Workbook. Use formulas, format cells, organize sheet tabs and save your work locally.",
    imageAlt: "Kryon Workbook and the Kryon dragon with a spreadsheet and bar chart",
    category: "BusinessApplication"
  },
  {
    name: "Clock",
    path: "/live/clock/",
    title: "Kryon Clock – World Clock, Alarms and Timers",
    description:
      "Use Kryon Clock in your browser. Set alarms, run timers, time laps with the stopwatch and follow cities around the world. Your settings stay in your browser.",
    imageAlt: "Kryon Clock and the Kryon dragon with a round clock",
    category: "UtilitiesApplication"
  },
  {
    name: "Terminal",
    path: "/live/terminal/",
    title: "Kryon Terminal – Interactive Terminal Demo",
    description:
      "Try typing, ANSI colors and scrollback in Kryon Terminal’s browser demo. Explore the terminal display without connecting to a shell or running commands.",
    imageAlt: "Kryon Terminal and the Kryon dragon with a terminal prompt",
    category: "DeveloperApplication"
  },
  {
    name: "Modules",
    path: "/modules/",
    title: "Kryon Modules – Ziran Package Catalog",
    description:
      "Learn how Kryon Modules brings Ziran package versions, build status, documentation and ZX downloads together. Find the source and build the catalog.",
    imageAlt: "Kryon Modules and the Kryon dragon with a package",
    category: "DeveloperApplication"
  }
];
const home = {
  path: "/",
  title: "Kryon – Desktop and Browser Apps Built with Ziran",
  description:
    "Try Kryon Explorer, Kanban, Workbook, Clock and Terminal in your browser. Discover the Modules package catalog and learn how to build each app with Ziran.",
  imageAlt: "The Kryon dragon and the names of the six Kryon apps",
  schema: {
    "@type": "WebSite",
    name: "Kryon",
    hasPart: apps.map(({ name, path }) => ({
      "@type": "WebPage",
      name: `Kryon ${name}`,
      url: origin + path
    }))
  }
};
const guide = {
  path: "/getting-started",
  title: "Build Kryon Apps from Source with the Ziran SDK",
  description:
    "Build Kryon apps from source. Find Ziran SDK commands and entry files for Explorer, Kanban, Workbook, Clock, Terminal and the Modules catalog.",
  image: "/assets/build-preview.jpg",
  imageAlt: "Build Kryon apps with the Ziran SDK and the Kryon dragon",
  schema: { "@type": "TechArticle" }
};

function head(page) {
  const { title, description, path, imageAlt } = page;
  const url = origin + path;
  const image = origin + (page.image ?? `${path}preview.jpg`);
  const schema = {
    "@context": "https://schema.org",
    ...(page.schema ?? {
      "@type": "WebApplication",
      name: `Kryon ${page.name}`,
      applicationCategory: page.category,
      operatingSystem: "Any",
      browserRequirements: "Requires JavaScript and WebAssembly",
      isAccessibleForFree: true
    }),
    headline: title,
    url,
    description,
    image,
    inLanguage: "en"
  };
  return `<title>${title}</title>
  <meta name="description" content="${description}">
  <meta name="robots" content="max-image-preview:large">
  <link rel="canonical" href="${url}">
  <link rel="icon" href="/favicon.ico?v=jade" sizes="16x16 32x32 48x48 64x64">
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

function updateHead(page) {
  const file = new URL(
    `.${page.path}${page.path.endsWith("/") ? "index.html" : ".html"}`,
    site
  );
  const html = readFileSync(file, "utf8");
  const metadata = /<!-- metadata -->[\s\S]*?<!-- end metadata -->/;
  if (!metadata.test(html)) {
    throw new Error(`Missing metadata markers in ${file}`);
  }
  writeFileSync(
    file,
    html.replace(
      metadata,
      `<!-- metadata -->\n  ${head(page)}\n  <!-- end metadata -->`
    )
  );
}

const template = readFileSync(new URL("./live.html.in", import.meta.url), "utf8");
const nativePreloads = `  <link rel="modulepreload" href="./index-native-module.mjs">
  <link rel="preload" as="fetch" crossorigin href="./index.wasm">\n`;
for (const app of apps) {
  if (!app.path.startsWith("/live/")) {
    updateHead(app);
    continue;
  }
  const dir = new URL(`.${app.path}`, site);
  const digest = (file, encoding) =>
    createHash("sha256")
      .update(readFileSync(new URL(file, dir)))
      .digest(encoding);
  // The CDN caches JavaScript longer than the ZX file whose integrity it checks.
  const version = digest("index.js", "hex").slice(0, 16);
  const html = template
    .replace("{{head}}", head(app))
    .replace("{{nativePreloads}}", nativePreloads)
    .replace("{{description}}", app.description)
    .replace("{{requirements}}", "JavaScript in a browser with WebAssembly support")
    .replaceAll("{{app}}", app.name)
    .replaceAll("{{version}}", version)
    .replaceAll("{{integrity}}", "sha256-" + digest("index-web.zx", "base64"));
  writeFileSync(new URL("index.html", dir), html);
}
updateHead(home);
updateHead(guide);
const pages = [home, guide, ...apps];
writeFileSync(
  new URL("sitemap.xml", site),
  `<?xml version="1.0" encoding="UTF-8"?>
<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">
${pages.map(({ path }) => `  <url><loc>${origin}${path}</loc></url>`).join("\n")}
</urlset>
`
);
