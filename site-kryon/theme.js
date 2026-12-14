(function () {
  var root = document.documentElement;
  var saved;
  var queryTheme = new URLSearchParams(location.search).get("theme");
  if (queryTheme === "dark" || queryTheme === "light") {
    root.dataset.theme = queryTheme;
  } else {
    try {
      saved = localStorage.getItem("kryon-theme");
    } catch (_) {}
    if (saved === "dark" || saved === "light") {
      root.dataset.theme = saved;
    } else {
      root.dataset.theme = matchMedia("(prefers-color-scheme: dark)").matches
        ? "dark"
        : "light";
    }
  }
  var toggle = document.querySelector(".theme-toggle");
  function updateThemeLabel() {
    if (toggle) {
      toggle.setAttribute(
        "aria-label",
        root.dataset.theme === "dark" ? "Switch to light theme" : "Switch to dark theme"
      );
    }
  }
  updateThemeLabel();
  if (toggle) {
    toggle.addEventListener("click", function () {
      var next = root.dataset.theme === "dark" ? "light" : "dark";
      root.dataset.theme = next;
      try {
        localStorage.setItem("kryon-theme", next);
      } catch (_) {}
      updateThemeLabel();
    });
  }
  var menu = document.querySelector(".menu-button");
  var nav = document.getElementById("primary-nav");
  function closeMenu() {
    if (!menu || !nav) {
      return;
    }
    menu.setAttribute("aria-expanded", "false");
    nav.classList.remove("is-open");
  }
  if (menu && nav) {
    menu.addEventListener("click", function () {
      var open = menu.getAttribute("aria-expanded") !== "true";
      menu.setAttribute("aria-expanded", String(open));
      nav.classList.toggle("is-open", open);
    });
  }
  if (nav) {
    nav.addEventListener("click", function (event) {
      if (event.target.closest("a")) {
        closeMenu();
      }
    });
  }
  document.addEventListener("keydown", function (event) {
    if (event.key === "Escape") {
      closeMenu();
    }
  });
})();
