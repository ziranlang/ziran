"use strict";

const gallery = document.querySelector("#apps");
const statusLine = document.querySelector("#gallery-status");
const publishers = document.querySelector("#publishers");
const search = document.querySelector(".search-apps input");
const viewer = document.querySelector("#viewer");
const address = new URL(location.href);
let catalog = [];
let visible = [];
let selected = 0;
let publisher = address.searchParams.get("publisher");

function node(tag, text) {
  const element = document.createElement(tag);
  element.textContent = text;
  return element;
}

function preview(element, app) {
  element.className = `art ${app.preview} ${app.color}`;
  const image = element.querySelector("img");
  image.alt = `${app.name} ${app.preview}`;
  image.src = `/showcase/images/${app.id}.webp`;
}

function selectApp(index) {
  selected = (index + visible.length) % visible.length;
  const app = visible[selected];
  preview(viewer.querySelector(".art"), app);
  viewer.querySelector("#publisher").textContent = app.publisher;
  viewer.querySelector("#app-name").textContent = app.name;
  viewer.querySelector("#description").textContent = app.description;
  viewer.querySelector(".paging span").textContent =
    `${selected + 1} / ${visible.length}`;
  viewer.querySelector(".paging").hidden = visible.length === 1;
  const link = viewer.querySelector("#open-app");
  link.href = app.url;
  link.textContent =
    new URL(app.url).hostname === "git.waozi.xyz" ? "View project ↗" : "Open app ↗";
  address.searchParams.set("app", app.id);
  history.replaceState(null, "", address);
  if (!viewer.open) {
    viewer.showModal();
  }
}

function render() {
  const query = search.value.trim().toLowerCase();
  visible = catalog.filter(
    (app) =>
      (!publisher || app.publisher === publisher) &&
      `${app.name} ${app.description} ${app.publisher}`.toLowerCase().includes(query)
  );
  for (const button of publishers.children) {
    button.setAttribute("aria-pressed", String(button.value === (publisher || "")));
  }
  gallery.replaceChildren(
    ...visible.map((app, index) => {
      const button = node("button", "");
      button.type = "button";
      button.setAttribute("aria-haspopup", "dialog");
      button.setAttribute("aria-label", `Preview ${app.name} by ${app.publisher}`);
      const art = node("div", "");
      const image = document.createElement("img");
      if (index > 5) {
        image.loading = "lazy";
      }
      art.append(image);
      preview(art, app);
      const title = node("div", "");
      title.className = "card-title";
      title.append(node("strong", app.name), node("span", app.publisher));
      button.append(art, title, node("p", app.description));
      button.addEventListener("click", () => selectApp(index));
      return button;
    })
  );
  statusLine.hidden = visible.length > 0;
  statusLine.textContent = visible.length ? "" : "No matching apps.";
}

async function load() {
  const response = await fetch("/showcase/apps.json");
  if (!response.ok) {
    throw Error("Cannot load catalog");
  }
  catalog = await response.json();
  const used = new Set();
  for (const app of catalog) {
    if (
      !/^[a-z0-9-]+$/.test(app.id) ||
      used.has(app.id) ||
      new URL(app.url).protocol !== "https:" ||
      !["screenshot", "icon"].includes(app.preview) ||
      !["sand", "sky", "mint", "lilac", "peach"].includes(app.color) ||
      ![app.name, app.publisher, app.description].every(
        (value) => typeof value === "string" && value.trim()
      )
    ) {
      throw Error("Invalid catalog entry");
    }
    used.add(app.id);
  }
  const groups = [...new Set(catalog.map((app) => app.publisher))].sort();
  if (!groups.includes(publisher)) {
    publisher = null;
  }
  for (const group of ["", ...groups]) {
    const button = node("button", group || "All");
    button.value = group;
    button.addEventListener("click", () => {
      publisher = group;
      if (group) {
        address.searchParams.set("publisher", group);
      } else {
        address.searchParams.delete("publisher");
      }
      history.replaceState(null, "", address);
      render();
    });
    publishers.append(button);
  }
  render();
  const initial = visible.findIndex(
    (app) => app.id === address.searchParams.get("app")
  );
  if (initial >= 0) {
    selectApp(initial);
  }
  search.addEventListener("input", render);
}

viewer.addEventListener("close", () => {
  address.searchParams.delete("app");
  history.replaceState(null, "", address);
});
viewer.addEventListener("click", (event) => {
  if (event.target === viewer) {
    viewer.close();
  }
});
viewer.addEventListener("keydown", (event) => {
  if (event.key === "ArrowLeft") {
    selectApp(selected - 1);
  }
  if (event.key === "ArrowRight") {
    selectApp(selected + 1);
  }
});
viewer
  .querySelector("#previous")
  .addEventListener("click", () => selectApp(selected - 1));
viewer.querySelector("#next").addEventListener("click", () => selectApp(selected + 1));
load().catch(() => {
  statusLine.hidden = false;
  statusLine.textContent = "The gallery could not load. Please reload the page.";
});
