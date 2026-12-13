const gallery = document.getElementById("mui");
const grid = gallery.querySelector(".gallery-grid");
const filters = gallery.querySelector(".gallery-filters");
const search = document.getElementById("gallery-query");
const status = document.getElementById("gallery-status");
const template = document.getElementById("gallery-card");
const dialog = document.getElementById("gallery-code");
const copy = document.getElementById("gallery-copy");
const indexURL = new URL("./mui-runtime/examples.json", import.meta.url);

function showSource(title, demo) {
  document.getElementById("gallery-code-title").textContent = title;
  const code = dialog.querySelector("code");
  code.replaceChildren();
  const tokens =
    /("(?:\\.|[^"\\])*")|(<\/?\w+)|\b(?:import|from|export|default|const|function|return|true|false|null)\b/g;
  let offset = 0;
  for (const token of demo.source.matchAll(tokens)) {
    const span = document.createElement("span");
    span.className = token[1] ? "string" : token[2] ? "tag" : "keyword";
    span.textContent = token[0];
    code.append(demo.source.slice(offset, token.index), span);
    offset = token.index + token[0].length;
  }
  code.append(demo.source.slice(offset));
  document.getElementById("gallery-components").textContent =
    demo.components.join(" · ");
  copy.textContent = "Copy TSX";
  dialog.showModal();
  code.parentElement.scrollTo(0, 0);
}

copy.addEventListener("click", async () => {
  try {
    await navigator.clipboard.writeText(dialog.querySelector("code").textContent);
    copy.textContent = "Copied";
  } catch {
    copy.textContent = "Copy failed";
  }
});

// Only mount nearby previews. Preserve any example the visitor has used, so
// scrolling or narrowing a search never discards edits or resets a control.
const previews = new IntersectionObserver(
  (entries) => {
    for (const { target, isIntersecting } of entries) {
      if (isIntersecting && !target.firstChild) {
        mount(target);
      } else if (!isIntersecting && !target.dataset.used && target.firstChild) {
        // Keep tall cards from collapsing above the viewport while scrolling.
        target.style.minHeight = target.firstChild.style.height;
        target.replaceChildren();
      }
    }
  },
  { rootMargin: "250px 0px" }
);

let scriptURL;

function mount(target) {
  const frame = document.createElement("iframe");
  frame.title = target.dataset.title + " live example";
  frame.srcdoc = `<!doctype html><html lang="en" id="${target.dataset.name}">
    <meta charset="utf-8"><meta name="color-scheme" content="light dark">
    <body><script type="module">
      try {
        await import(${JSON.stringify(scriptURL)});
        const frame = window.frameElement;
        const view = document.querySelector("main");
        if (frame && view) {
          const resize = () => {
            frame.style.height = view.offsetHeight + "px";
            frame.parentElement.style.minHeight = "";
          };
          new ResizeObserver(resize).observe(view);
          resize();
          const preserve = () => { frame.parentElement.dataset.used = "true"; };
          document.addEventListener("pointerdown", preserve, {once: true});
          document.addEventListener("keydown", preserve, {once: true});
        }
      } catch (error) {
        document.body.textContent = "Example failed to load. Use Reset to retry.";
        console.error(error);
      }
    </script></body></html>`;
  target.replaceChildren(frame);
}

function makeCard(name, demo) {
  const card = template.content.firstElementChild.cloneNode(true);
  const title = name.replace(/([a-z])([A-Z])/g, "$1 $2").replace(" And ", " and ");
  card.querySelector("h3").textContent = title;
  const target = card.querySelector(".gallery-demo");
  target.dataset.name = name;
  target.dataset.title = title;
  const reset = card.querySelector(".gallery-reset");
  reset.setAttribute("aria-label", `Reset ${title}`);
  reset.addEventListener("click", () => {
    delete target.dataset.used;
    mount(target);
  });
  const source = card.querySelector(".gallery-source");
  source.setAttribute("aria-label", `View ${title} source`);
  source.addEventListener("click", () => showSource(title, demo));
  grid.append(card);
  previews.observe(target);
  return {
    card,
    ...demo,
    terms: [name, ...demo.components].map((term) => term.toLowerCase())
  };
}

async function start() {
  const response = await fetch(indexURL);
  if (!response.ok) {
    throw Error(`Material gallery HTTP ${response.status}`);
  }
  const { script, demos } = await response.json();
  scriptURL = new URL(script, indexURL).href;
  const entries = Object.entries(demos).map(([name, demo]) => makeCard(name, demo));
  const components = new Set(entries.flatMap((entry) => entry.components));
  document.getElementById("gallery-intro").textContent =
    `Explore ${components.size} components in ${entries.length} live Ziran examples. Use </> to view or copy the TSX.`;
  const categories = ["All", ...new Set(entries.map((entry) => entry.category))];
  let category = "All";

  function filter(component) {
    const term = search.value.replace(/\s+/g, "").toLowerCase();
    let count = 0;
    for (const entry of entries) {
      const match = component
        ? entry.components.includes(component)
        : entry.terms.some((name) => name.includes(term));
      entry.card.hidden = !match || (category !== "All" && category !== entry.category);
      if (!entry.card.hidden) {
        count++;
      }
    }
    for (const button of filters.children) {
      button.setAttribute("aria-pressed", String(button.textContent === category));
    }
    status.textContent = count
      ? `${count} ${count === 1 ? "example" : "examples"}`
      : "No matching examples. Try a different name or category.";
    status.classList.toggle("visually-hidden", count > 0);
  }

  function applyFilter() {
    if (location.hash.startsWith("#mui/")) {
      history.replaceState(null, "", "#mui");
    }
    filter();
    if (gallery.getBoundingClientRect().top < 0) {
      gallery.scrollIntoView();
    }
  }

  for (const label of categories) {
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = label;
    button.addEventListener("click", () => {
      category = label;
      applyFilter();
    });
    filters.append(button);
  }
  search.addEventListener("input", applyFilter);

  function openComponent() {
    const component = location.hash.slice("#mui/".length);
    if (location.hash.startsWith("#mui/") && components.has(component)) {
      category = "All";
      search.value = component;
      filter(component);
      gallery.scrollIntoView();
    } else if (location.hash === "#mui") {
      category = "All";
      search.value = "";
      filter();
    }
  }
  window.addEventListener("hashchange", openComponent);
  filter();
  openComponent();
}

start().catch((error) => {
  status.textContent = "Could not load Material UI examples. Reload to retry.";
  console.error(error);
});
