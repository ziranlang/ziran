"use strict";

const storageKey = "ziran-mui-theme";
const defaults = { mode: "system", color: "#1976d2", radius: 6, density: "normal" };
const colors = /^#[0-9a-f]{6}$/i;
const densities = { compact: [32, 4, 10], normal: [36, 6, 13], roomy: [44, 10, 16] };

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
const siteMode = () => document.documentElement.dataset.theme;

let darkTones = [];

function readDarkTones(doc) {
  if (darkTones.length) {
    return false;
  }
  for (const sheet of doc.styleSheets) {
    for (const rule of sheet.cssRules) {
      if (rule.selectorText === ".mui-dark") {
        darkTones = rule.style.cssText
          .split(";")
          .map((declaration) => declaration.trim())
          .filter(Boolean);
        return true;
      }
    }
  }
  return false;
}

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

function themeCSS(mode = theme.mode) {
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
    const tones = night ? darkTones.map((declaration) => `  ${declaration};`) : [];
    const lines = tones.concat(
      Object.entries(tokens).map(([key, value]) => `  --mui-${key}: ${value};`)
    );
    return `:root .mui {\n  color-scheme: ${night ? "dark" : "light"};\n${lines.join("\n")}\n}\n`;
  }
  const night = mode === "dark";
  let css = rules(night, { ...base, ...palette(night) });
  if (mode === "system") {
    css += `\n@media (prefers-color-scheme: dark) {\n${rules(true, palette(true)).trim().replace(/^/gm, "  ")}\n}\n`;
  }
  return (
    css +
    `
.mui button:is(.mui-text, .mui-outlined):enabled:not(.mui-error, .mui-secondary, .mui-success, .mui-warning, .mui-info, .mui-inherit) {
  color: var(--mui-primary-ink);
}
`
  );
}

function paintPage() {
  document.documentElement.style.setProperty(
    "--accent",
    accentColor(siteMode() === "dark")
  );
}
// Set the saved palette before the first paint, including on direct links.
paintPage();

function init() {
  navigation();
  const stage = document.querySelector(".example .preview");
  const form = document.querySelector(".theme");
  const download = byId("stylesheet");
  const previewCSS = byId("base-css")?.content.textContent;
  // The preview follows the site unless the editor specifies a palette.
  // Downloaded stylesheets keep the editor's actual system media query.
  function previewTheme() {
    return themeCSS(theme.mode === "system" ? siteMode() : theme.mode);
  }
  function update() {
    paintPage();
    for (const frame of document.querySelectorAll(".preview iframe")) {
      const style = frame.contentDocument?.getElementById("theme");
      if (style) {
        style.textContent = previewTheme();
      }
    }
    if (!form) {
      return;
    }
    const css = themeCSS();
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
    const themeFile = byId("theme-download");
    if (themeFile) {
      if (themeFile.href) {
        URL.revokeObjectURL(themeFile.href);
      }
      themeFile.href = URL.createObjectURL(new Blob([css], { type: "text/css" }));
    }
    const fullCSS = previewCSS ? previewCSS + "\n" + css : css;
    byId("css").firstElementChild.textContent = fullCSS;
    if (download.href) {
      URL.revokeObjectURL(download.href);
    }
    download.href = URL.createObjectURL(new Blob([fullCSS], { type: "text/css" }));
    if (!byId("css").hidden) {
      Prism.highlightElement(byId("css").firstElementChild);
      byId("download").href = download.href;
    }
  }
  function save() {
    update();
    try {
      localStorage.setItem(storageKey, JSON.stringify(theme));
    } catch {
      byId("storage-warning").hidden = false;
    }
  }
  document.addEventListener("site-theme-change", update);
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
  function configure(doc) {
    const style = doc.createElement("style");
    style.id = "theme";
    doc.head.append(style);
    if (readDarkTones(doc)) {
      update();
    } else {
      style.textContent = previewTheme();
    }
  }
  update();
  const demos = document.querySelectorAll(".demo .preview");
  if (demos.length) {
    const visible = new IntersectionObserver(
      (entries) => {
        for (const entry of entries) {
          if (entry.isIntersecting) {
            visible.unobserve(entry.target);
            mount(entry.target, configure);
          }
        }
      },
      { rootMargin: "800px 0px" }
    );
    for (const demo of demos) {
      visible.observe(demo);
    }
  }
  if (!stage) {
    return;
  }
  previewTools(stage, configure);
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
}

document.addEventListener("DOMContentLoaded", init);
