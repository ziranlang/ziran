"use strict";

const storageKey = "ziran-mui-theme";
const defaults = { mode: "system", color: "#1976d2", radius: 6, density: "normal" };
const colors = /^#[0-9a-f]{6}$/i;
const systemDark = matchMedia("(prefers-color-scheme: dark)");
const densities = { compact: [32, 4, 10], normal: [36, 6, 13], roomy: [44, 10, 16] };
const byId = (id) => document.getElementById(id);

function loadTheme() {
  const theme = { ...defaults };
  try {
    const saved = JSON.parse(localStorage.getItem(storageKey));
    if (!saved) {
      return theme;
    }
    if (["system", "light", "dark"].includes(saved.mode)) {
      theme.mode = saved.mode;
    }
    if (colors.test(saved.color)) {
      theme.color = saved.color;
    }
    if (Number.isInteger(saved.radius) && saved.radius >= 0 && saved.radius <= 24) {
      theme.radius = saved.radius;
    }
    if (Object.hasOwn(densities, saved.density)) {
      theme.density = saved.density;
    }
  } catch {
    // A browser can disable persistent storage.
  }
  return theme;
}

let theme = loadTheme();
const dark = () =>
  theme.mode === "dark" || (theme.mode === "system" && systemDark.matches);

function luminance(hex) {
  const channels = hex.match(/[a-f\d]{2}/gi).map((pair) => {
    const value = parseInt(pair, 16) / 255;
    return value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4;
  });
  return channels[0] * 0.2126 + channels[1] * 0.7152 + channels[2] * 0.0722;
}

// Use a readable shade for links and unfilled controls, including when the
// custom fill is close to the background. Preserve the chosen hue.
function accentColor(night) {
  const rgb = theme.color.match(/[a-f\d]{2}/gi).map((pair) => parseInt(pair, 16));
  const target = night ? 255 : 0;
  for (let step = 0; step <= 20; step++) {
    const shade =
      "#" +
      rgb
        .map((value) =>
          Math.round(value + ((target - value) * step) / 20)
            .toString(16)
            .padStart(2, "0")
        )
        .join("");
    if (night ? luminance(shade) >= 0.4 : luminance(shade) <= 0.14) {
      return shade;
    }
  }
}

// Keep the chosen fill color intact and use a contrasting label on top of it.
function palette(night) {
  const color = theme.color;
  const light = luminance(color) > 0.179;
  const contrast = light ? "#000000" : "#ffffff";
  const ink = night ? "#eaf2ff" : "#0c1a2e";
  const tint = night ? "#132236" : "#ffffff";
  const mix = (destination, amount) =>
    `color-mix(in srgb, ${color}, ${destination} ${amount}%)`;
  return {
    "primary-main": color,
    "primary-ink": accentColor(night),
    "primary-contrast": contrast,
    "primary-hover": mix(light ? "white" : "black", 12),
    "primary-pressed": mix(light ? "white" : "black", 22),
    "primary-container": mix(tint, night ? 68 : 88),
    "primary-on-container": mix(ink, 78),
    selected: mix(tint, night ? 64 : 83),
    hover: mix(tint, 90),
    background: night ? "#101c2b" : "#f7f9fc",
    text: ink,
    "text-secondary": night ? "#b5c5da" : "#52647a",
    surface: night ? "#1c2a3d" : "#ffffff",
    "surface-raised": night ? "#20314b" : "#ffffff",
    "surface-container": night ? "#243650" : "#eff4fa",
    divider: night ? "#40516b" : "#c4cdd5",
    outline: night ? "#83919d" : "#8796a5"
  };
}

function themeCSS() {
  const [height, vertical, horizontal] = densities[theme.density];
  const radius = `${theme.radius}px`;
  const base = {
    radius,
    "radius-button": radius,
    "radius-card": radius,
    "radius-dialog": radius,
    "control-height": `${height}px`,
    "control-padding": `${vertical}px ${horizontal}px`,
    "field-padding": `${vertical + 3}px ${horizontal}px`,
    "item-padding": `${vertical + 4}px ${horizontal}px`
  };
  function rules(night, tokens) {
    const lines = Object.entries(tokens).map(
      ([key, value]) => `  --mui-${key}: ${value};`
    );
    return `:root .mui {\n  color-scheme: ${night ? "dark" : "light"};\n${lines.join("\n")}\n}\n`;
  }
  const night = theme.mode === "dark";
  let css = rules(night, { ...base, ...palette(night) });
  if (theme.mode === "system") {
    css += `\n@media (prefers-color-scheme: dark) {\n${rules(true, palette(true)).trim().replace(/^/gm, "  ")}\n}\n`;
  }
  return (
    css +
    `
.mui button:is(.mui-text, .mui-outlined):enabled:not(.mui-error, .mui-secondary, .mui-success, .mui-warning, .mui-info) {
  color: var(--mui-primary-ink);
}
`
  );
}

function paintPage() {
  document.documentElement.dataset.mode = dark() ? "dark" : "light";
  document.documentElement.style.setProperty("--accent", accentColor(dark()));
}
// Set the saved palette before the first paint, including on direct links.
paintPage();

function navigation() {
  const nav = document.querySelector("nav");
  const drawer = byId("drawer");
  const finder = byId("finder");
  const input = finder.querySelector("input");
  const results = finder.querySelector(".results");
  const links = Array.from(nav.querySelectorAll("details a:not(:first-of-type)"));
  const current = nav.querySelector('[aria-current="page"]');
  const mobile = matchMedia("(max-width: 850px)");
  function placeNav() {
    drawer.close();
    (mobile.matches ? drawer : document.querySelector("aside")).append(nav);
  }
  function reveal() {
    if (current && current.offsetTop > nav.clientHeight - 50) {
      nav.scrollTop = current.offsetTop - nav.clientHeight / 2;
    }
  }
  placeNav();
  reveal();
  mobile.addEventListener("change", placeNav);
  byId("menu").onclick = () => {
    drawer.showModal();
    reveal();
  };
  for (const dialog of [drawer, finder]) {
    dialog.addEventListener("click", (event) => {
      if (event.target === dialog) {
        dialog.close();
      }
    });
  }
  function search() {
    const term = input.value.toLowerCase().replace(/[\s-]+/g, "");
    function rank(link) {
      const names = [
        link.textContent.toLowerCase().replace(/\s+/g, ""),
        link.pathname.slice(5).replaceAll("-", "")
      ];
      if (names.includes(term)) {
        return 0;
      }
      if (names.some((name) => name.startsWith(term))) {
        return 1;
      }
      if (names.some((name) => name.includes(term))) {
        return 2;
      }
      return 3;
    }
    const found = links
      .filter((link) => rank(link) < 3)
      .sort((a, b) => rank(a) - rank(b));
    results.replaceChildren(
      ...found.map((link) => {
        const result = link.cloneNode(true);
        const category = document.createElement("small");
        category.textContent = link
          .closest("details")
          .querySelector("summary").textContent;
        result.append(category);
        return result;
      })
    );
    results.scrollTop = 0;
    finder.querySelector("p").hidden = found.length > 0;
  }
  byId("find").onclick = () => {
    input.value = "";
    search();
    finder.showModal();
    input.focus();
  };
  input.addEventListener("input", search);
  input.addEventListener("keydown", (event) => {
    if (event.key === "Enter") {
      event.preventDefault();
      results.firstElementChild?.click();
    }
  });
  finder.addEventListener("keydown", (event) => {
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      event.preventDefault();
      const active = document.activeElement;
      const next =
        event.key === "ArrowDown"
          ? active === input
            ? results.firstElementChild
            : active.nextElementSibling
          : active.previousElementSibling;
      (next || input).focus();
    }
  });
  document.addEventListener("keydown", (event) => {
    if (
      event.key === "/" &&
      !finder.open &&
      !drawer.open &&
      !event.ctrlKey &&
      !event.altKey &&
      !event.metaKey &&
      !event.target.matches("input,textarea")
    ) {
      event.preventDefault();
      byId("find").click();
    }
  });
}

function mount(stage) {
  const frame = document.createElement("iframe");
  frame.title = document.querySelector("h1").textContent + " live preview";
  const status = stage.querySelector('[role="status"]');
  status.hidden = false;
  frame.srcdoc = `<!doctype html><html lang="en" id="${stage.dataset.view}">
  <meta charset="utf-8"><body><script type="module">
    try {
      await import(${JSON.stringify(stage.dataset.runtime)});
      window.frameElement?.dispatchEvent(new Event('preview-ready'));
    } catch (error) {
      window.frameElement?.dispatchEvent(new Event('preview-error'));
      console.error(error);
    }
  </script></body></html>`;
  frame.addEventListener("preview-ready", () => {
    const doc = frame.contentDocument;
    const style = doc.createElement("style");
    style.id = "theme";
    style.textContent = themeCSS();
    doc.head.append(style);
    const view = doc.querySelector("main");
    const resize = () => {
      frame.style.height = view.offsetHeight + "px";
    };
    new frame.contentWindow.ResizeObserver(resize).observe(view);
    resize();
    status.hidden = true;
    frame.classList.add("ready");
  });
  frame.addEventListener("preview-error", () => {
    status.textContent = "Preview failed to load. Select Reset to retry.";
  });
  stage.querySelector("iframe")?.remove();
  stage.append(frame);
}

function init() {
  navigation();
  const stage = document.querySelector(".preview");
  const form = document.querySelector(".theme");
  const mode = byId("mode");
  const download = byId("download");
  const previewCSS = byId("base-css")?.content.textContent;
  function update() {
    paintPage();
    mode.title = dark() ? "Switch to light mode" : "Switch to dark mode";
    mode.setAttribute("aria-label", mode.title);
    if (!form) {
      return;
    }
    const css = themeCSS();
    const style = stage
      .querySelector("iframe")
      ?.contentDocument?.getElementById("theme");
    if (style) {
      style.textContent = css;
    }
    form.elements.mode.value = theme.mode;
    form.elements.density.value = theme.density;
    form.elements.radius.value = theme.radius;
    form.querySelector("output").value = `${theme.radius} px`;
    form.elements.color.value = theme.color;
    if (document.activeElement !== form.elements.hex) {
      form.elements.hex.value = theme.color;
    }
    for (const button of form.querySelectorAll("[data-color]")) {
      button.style.backgroundColor = button.dataset.color;
      button.setAttribute("aria-pressed", String(button.dataset.color === theme.color));
    }
    const fullCSS = previewCSS ? previewCSS + "\n" + css : css;
    byId("css").firstElementChild.textContent = fullCSS;
    if (download.href) {
      URL.revokeObjectURL(download.href);
    }
    download.href = URL.createObjectURL(new Blob([fullCSS], { type: "text/css" }));
  }
  function save() {
    update();
    try {
      localStorage.setItem(storageKey, JSON.stringify(theme));
    } catch {
      byId("storage-warning").hidden = false;
    }
  }
  mode.onclick = () => {
    theme.mode = dark() ? "light" : "dark";
    save();
  };
  systemDark.addEventListener("change", update);
  window.addEventListener("pageshow", (event) => {
    if (event.persisted) {
      theme = loadTheme();
      update();
    }
  });
  window.addEventListener("storage", (event) => {
    if (event.key === storageKey) {
      theme = loadTheme();
      update();
    }
  });
  update();
  if (!stage) {
    return;
  }
  mount(stage);
  byId("reset").onclick = () => mount(stage);
  const customize = byId("customize");
  if (customize) {
    customize.onclick = () => {
      const options = byId("options");
      options.hidden = !options.hidden;
      customize.setAttribute("aria-expanded", String(!options.hidden));
      customize.textContent = options.hidden ? "Customize" : "Done";
      stage.closest(".example").classList.toggle("editing", !options.hidden);
    };
  }
  form.onsubmit = (event) => event.preventDefault();
  form.oninput = (event) => {
    const { name, value } = event.target;
    if (name === "hex") {
      if (!colors.test(value)) {
        return;
      }
      theme.color = value.toLowerCase();
    } else {
      theme[name] = name === "radius" ? Number(value) : value;
    }
    save();
  };
  form.elements.hex.onblur = () => {
    form.elements.hex.value = theme.color;
  };
  for (const button of form.querySelectorAll("[data-color]")) {
    button.onclick = () => {
      theme.color = button.dataset.color;
      save();
    };
  }
  byId("defaults").onclick = () => {
    theme = { ...defaults };
    save();
  };
  const copy = byId("copy");
  let timer;
  const label = () => (byId("tsx").hidden ? "Copy CSS" : "Copy TSX");
  for (const button of document.querySelectorAll("[data-tab]")) {
    button.onclick = () => {
      for (const tab of document.querySelectorAll("[data-tab]")) {
        const selected = tab === button;
        tab.setAttribute("aria-pressed", String(selected));
        byId(tab.dataset.tab).hidden = !selected;
      }
      copy.textContent = label();
    };
  }
  copy.onclick = async () => {
    try {
      await navigator.clipboard.writeText(
        document.querySelector("pre:not([hidden]) code").textContent
      );
      copy.textContent = "Copied";
    } catch {
      copy.textContent = "Copy failed";
    }
    clearTimeout(timer);
    timer = setTimeout(() => {
      copy.textContent = label();
    }, 1600);
  };
}

document.addEventListener("DOMContentLoaded", init);
