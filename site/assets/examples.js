"use strict";

const cards = [...document.querySelectorAll(".examples-grid article")];
const filters = [...document.querySelectorAll(".example-controls button")];
const search = document.querySelector(".example-controls input");
const empty = document.getElementById("empty");

function renderExample(stage) {
  mount(stage, (doc) => {
    if (stage.dataset.view === "love") {
      const canvas = doc.querySelector("canvas");
      canvas.style.cssText += ";margin:auto;max-width:100%;height:auto";
    }
  });
}

const previews = new IntersectionObserver(
  (entries) => {
    for (const entry of entries) {
      const stage = entry.target;
      if (entry.isIntersecting && !stage.querySelector("iframe")) {
        renderExample(stage);
      }
    }
  },
  { rootMargin: "120px" }
);

for (const card of cards) {
  const stage = card.querySelector(".preview");
  card.querySelector("button").onclick = () => renderExample(stage);
  previews.observe(stage);
}

document.addEventListener("site-theme-change", () => {
  for (const frame of document.querySelectorAll(".preview iframe.ready")) {
    frame.contentDocument.body.id = document.documentElement.dataset.theme;
  }
});

function filterExamples(selected) {
  for (const button of filters) {
    button.setAttribute("aria-pressed", String(selected === button));
  }
  const term = search.value.trim().toLowerCase();
  for (const card of cards) {
    const label = card.querySelector("header").textContent.toLowerCase();
    card.hidden =
      (selected !== filters[0] && selected.textContent !== card.dataset.group) ||
      !label.includes(term);
    if (card.hidden) {
      card.querySelector("iframe")?.remove();
    }
  }
  empty.hidden = cards.some((card) => !card.hidden);
}

for (const button of filters) {
  button.onclick = () => filterExamples(button);
}
search.oninput = () =>
  filterExamples(
    filters.find((button) => button.getAttribute("aria-pressed") === "true")
  );
empty.querySelector("button").onclick = () => {
  search.value = "";
  filterExamples(filters[0]);
  search.focus();
};
