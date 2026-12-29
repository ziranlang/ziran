"use strict";

// The /ui chooser: one tablist of frameworks, one visible detail panel whose
// live preview mounts only while selected, and per-block code-tab bars.
(() => {
  const storage = {
    get(key) {
      try {
        return localStorage.getItem(key);
      } catch {
        return null;
      }
    },
    set(key, value) {
      try {
        localStorage.setItem(key, value);
      } catch {
        /* The chooser also works without storage. */
      }
    }
  };

  const LANG_KEY = "ziran-example-language";
  const normalize = (raw) => ({ tsx: "ts", jsx: "js", py: "python" })[raw] || raw;
  const loveFix = (doc) => {
    if (doc.documentElement.id === "love") {
      doc.querySelector("canvas").style.margin = "auto";
    }
  };

  function mountStage(stage) {
    stage.querySelector("iframe")?.remove();
    const status = stage.querySelector('[role="status"]');
    status.hidden = false;
    status.textContent = "Loading preview…";
    if (typeof mount === "function") {
      mount(stage, loveFix);
    } else {
      status.textContent = "Preview failed to load.";
    }
  }

  // Code blocks: a tab bar on each block, remembering the last language site-wide.
  const languageSelectors = new Map();
  for (const block of document.querySelectorAll("[data-code-tabs]")) {
    const tabs = [...block.querySelectorAll('[role="tab"]')];
    const copy = block.querySelector("[data-copy]");
    let active = tabs[0];
    let timer;
    function selectTab(tab, persist) {
      clearTimeout(timer);
      active = tab;
      for (const item of tabs) {
        const selected = item === tab;
        item.setAttribute("aria-selected", String(selected));
        item.tabIndex = selected ? 0 : -1;
        document.getElementById(item.getAttribute("aria-controls")).hidden = !selected;
      }
      if (copy) {
        copy.textContent = "Copy";
      }
      if (persist && tab.dataset.lang) {
        const language = normalize(tab.dataset.lang);
        storage.set(LANG_KEY, language);
        for (const [other, update] of languageSelectors) {
          if (other === block) {
            continue;
          }
          const match = [...other.querySelectorAll('[role="tab"]')].find(
            (item) => normalize(item.dataset.lang) === language
          );
          if (match) {
            update(match, false);
          }
        }
      }
    }
    for (const [index, tab] of tabs.entries()) {
      tab.addEventListener("click", () => selectTab(tab, true));
      tab.addEventListener("keydown", (event) => {
        const next = {
          ArrowRight: index + 1,
          ArrowLeft: index - 1,
          Home: 0,
          End: tabs.length - 1
        }[event.key];
        if (next === undefined) {
          return;
        }
        event.preventDefault();
        const target = tabs[(next + tabs.length) % tabs.length];
        target.focus();
        selectTab(target, true);
      });
    }
    languageSelectors.set(block, selectTab);
    const saved = storage.get(LANG_KEY);
    selectTab(
      (saved && tabs.find((tab) => normalize(tab.dataset.lang) === saved)) || tabs[0],
      false
    );
    if (copy) {
      copy.addEventListener("click", async () => {
        try {
          await navigator.clipboard.writeText(
            document.getElementById(active.getAttribute("aria-controls")).textContent
          );
          copy.textContent = "Copied";
        } catch {
          copy.textContent = "Copy failed";
        }
        clearTimeout(timer);
        timer = setTimeout(() => {
          copy.textContent = "Copy";
        }, 1600);
      });
    }
  }

  // The framework chooser: one shared detail stage, previews mounted on demand.
  const tabs = [...document.querySelectorAll(".ui-card")];
  if (!tabs.length) {
    return;
  }
  const panels = new Map(
    tabs.map((tab) => [tab, document.getElementById(tab.getAttribute("aria-controls"))])
  );
  function select(tab) {
    for (const item of tabs) {
      const selected = item === tab;
      item.setAttribute("aria-selected", String(selected));
      item.tabIndex = selected ? 0 : -1;
      const panel = panels.get(item);
      panel.hidden = !selected;
      if (!selected) {
        // Hidden runtimes must not keep drawing.
        panel.querySelector(".preview iframe")?.remove();
      }
    }
    const stage = panels.get(tab).querySelector(".preview");
    if (stage) {
      mountStage(stage);
    }
    storage.set("ziran-ui-framework", tab.dataset.framework);
  }
  for (const [index, tab] of tabs.entries()) {
    tab.addEventListener("click", () => select(tab));
    tab.addEventListener("keydown", (event) => {
      const columns = tabs.filter(
        (item) => item.offsetTop === tabs[0].offsetTop
      ).length;
      const next = {
        ArrowDown: index + columns,
        ArrowUp: index - columns,
        ArrowRight: index + 1,
        ArrowLeft: index - 1,
        Home: 0,
        End: tabs.length - 1
      }[event.key];
      if (next === undefined) {
        return;
      }
      event.preventDefault();
      const target = tabs[(next + tabs.length) % tabs.length];
      target.focus();
      select(target);
    });
  }
  for (const button of document.querySelectorAll("[data-reset]")) {
    button.addEventListener("click", () => {
      mountStage(button.closest(".ui-detail").querySelector(".preview"));
    });
  }
  function fromHash() {
    const id = decodeURIComponent(location.hash.slice(1));
    return tabs.find((tab) => tab.dataset.framework === id);
  }
  const initial =
    fromHash() ||
    tabs.find((tab) => tab.dataset.framework === storage.get("ziran-ui-framework")) ||
    tabs[0];
  select(initial);
  window.addEventListener("hashchange", () => {
    const tab = fromHash();
    if (tab && panels.get(tab).hidden) {
      select(tab);
    }
  });
})();
