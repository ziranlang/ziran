"use strict";

const preference = "ziran-cui-mode";
const systemDark = matchMedia("(prefers-color-scheme: dark)");

function savedMode() {
  try {
    return localStorage.getItem(preference);
  } catch {
    return null;
  }
}

let mode = savedMode();

function paintPage() {
  const night = mode === "dark" || (!mode && systemDark.matches);
  const value = night ? "dark" : "light";
  document.documentElement.dataset.mode = value;
  const toggle = byId("mode");
  if (toggle) {
    toggle.title = night ? "Switch to light mode" : "Switch to dark mode";
    toggle.setAttribute("aria-label", toggle.title);
  }
  const frame = document.querySelector(".preview iframe");
  if (frame?.contentDocument?.body) {
    frame.contentDocument.body.id = value;
  }
}

paintPage();

document.addEventListener("DOMContentLoaded", () => {
  navigation();
  paintPage();
  byId("mode").onclick = () => {
    mode = document.documentElement.dataset.mode === "dark" ? "light" : "dark";
    paintPage();
    try {
      localStorage.setItem(preference, mode);
    } catch {
      byId("storage-warning").hidden = false;
    }
  };
  systemDark.addEventListener("change", paintPage);
  function refresh() {
    mode = savedMode();
    paintPage();
  }
  window.addEventListener("pageshow", (event) => {
    if (event.persisted) {
      refresh();
    }
  });
  window.addEventListener("storage", (event) => {
    if (event.key === preference) {
      refresh();
    }
  });
  const stage = document.querySelector(".preview");
  if (stage) {
    const reset = () => mount(stage, paintPage);
    byId("reset").onclick = reset;
    reset();
  }
  const source = byId("tsx");
  if (source) {
    sourceTools();
    byId("download").href = URL.createObjectURL(
      new Blob([source.textContent], { type: "text/plain" })
    );
  }
});
