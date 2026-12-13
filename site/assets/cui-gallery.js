"use strict";

function paintPage() {
  const frame = document.querySelector(".preview iframe");
  if (frame?.contentDocument?.body) {
    frame.contentDocument.body.id = document.documentElement.dataset.theme;
  }
}

document.addEventListener("DOMContentLoaded", () => {
  navigation();
  document.addEventListener("site-theme-change", paintPage);
  const stage = document.querySelector(".preview");
  if (stage) {
    const reset = () => mount(stage, paintPage);
    byId("reset").onclick = reset;
    reset();
  }
  if (byId("tsx")) {
    sourceTools();
  }
});
