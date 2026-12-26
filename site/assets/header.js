// Resolve the palette in the head, before any page or preview is painted.
(() => {
  const root = document.documentElement;
  const system = matchMedia("(prefers-color-scheme: dark)");
  const key = "ziran-theme";
  const valid = (value) => ["system", "light", "dark"].includes(value);
  const query = new URLSearchParams(location.search).get("theme");
  const preview = valid(query)
    ? query
    : root.dataset.embedTheme === "waozi"
      ? "light"
      : null;
  function preference() {
    try {
      const saved = localStorage.getItem(key);
      if (valid(saved)) {
        return saved;
      }
    } catch {
      // Storage may be disabled for an embedded page.
    }
    return "system";
  }
  let selected = preview || preference();
  function applyTheme() {
    const dark = selected === "system" ? system.matches : selected === "dark";
    root.dataset.theme = dark ? "dark" : "light";
    const color = document.querySelector('meta[name="theme-color"]');
    if (color) {
      color.content = dark ? "#14221e" : "#ffffff";
    }
    for (const input of document.querySelectorAll(".theme-switcher input")) {
      input.checked = input.value === selected;
    }
    document.dispatchEvent(new Event("site-theme-change"));
  }
  applyTheme();
  system.addEventListener("change", () => {
    if (selected === "system") {
      applyTheme();
    }
  });
  function refresh() {
    selected = preview || preference();
    applyTheme();
  }
  window.addEventListener("storage", (event) => {
    if (event.key === key || event.key === null) {
      refresh();
    }
  });
  window.addEventListener("pageshow", (event) => {
    if (event.persisted) {
      refresh();
    }
  });
  document.addEventListener("DOMContentLoaded", () => {
    applyTheme();
    const switcher = document.querySelector(".theme-switcher");
    switcher.addEventListener("change", (event) => {
      selected = event.target.value;
      applyTheme();
      try {
        localStorage.setItem(key, selected);
      } catch {
        switcher.title = "Storage unavailable. This choice applies to this page only.";
      }
    });

    const menu = document.querySelector(".menu-button");
    const nav = document.getElementById("primary-nav");
    const more = nav.querySelector(".nav-more");
    const isOpen = () => menu.getAttribute("aria-expanded") === "true";
    function closeMenu() {
      menu.setAttribute("aria-expanded", "false");
    }
    menu.addEventListener("click", () => {
      menu.setAttribute("aria-expanded", String(!isOpen()));
    });
    document.addEventListener("click", (event) => {
      if (!more.contains(event.target)) {
        more.open = false;
      }
      if (!menu.contains(event.target) && !nav.contains(event.target)) {
        closeMenu();
      }
    });
    document.addEventListener("focusin", (event) => {
      if (!more.contains(event.target)) {
        more.open = false;
      }
      if (!nav.contains(event.target) && event.target !== menu) {
        closeMenu();
      }
    });
    document.addEventListener("keydown", (event) => {
      if (event.key === "Escape" && more.open) {
        more.open = false;
        more.querySelector("summary").focus();
      } else if (event.key === "Escape" && isOpen()) {
        closeMenu();
        menu.focus();
      }
    });
  });
})();
