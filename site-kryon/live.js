// Tabs for the live apps. An app starts loading when its tab is first opened.
(function () {
  var tabs = Array.prototype.slice.call(
    document.querySelectorAll('.stage-tabs [role="tab"]')
  );
  var open = document.getElementById("stage-open");

  function show(tab) {
    tabs.forEach(function (other) {
      var selected = other === tab;
      var panel = document.getElementById(other.getAttribute("aria-controls"));
      other.setAttribute("aria-selected", String(selected));
      other.tabIndex = selected ? 0 : -1;
      panel.hidden = !selected;
      if (!selected) {
        return;
      }
      var frame = panel.querySelector("iframe");
      if (!frame.getAttribute("src")) {
        frame.setAttribute("src", frame.dataset.src);
      }
      open.setAttribute("href", frame.getAttribute("src"));
    });
  }

  function openLinkedApp() {
    var tab = document.getElementById("tab-" + location.hash.slice(1));
    if (tabs.indexOf(tab) < 0) {
      return;
    }
    show(tab);
    document.getElementById("try").scrollIntoView({ block: "start" });
  }
  window.addEventListener("hashchange", openLinkedApp);
  openLinkedApp();

  tabs.forEach(function (tab, index) {
    tab.addEventListener("click", function () {
      show(tab);
      if (location.hash && location.hash !== "#try") {
        history.replaceState(null, "", "#try");
      }
    });
    tab.addEventListener("keydown", function (event) {
      var step = event.key === "ArrowRight" ? 1 : event.key === "ArrowLeft" ? -1 : 0;
      if (!step) {
        return;
      }
      var next = tabs[(index + step + tabs.length) % tabs.length];
      next.focus();
      show(next);
    });
  });
})();
