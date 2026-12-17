(() => {
  const LANG_KEY = "ziran-example-language";

  const LANG_ALIASES = { tsx: "ts", c99: "c", py: "python" };

  function normalizeLang(raw) {
    return LANG_ALIASES[raw] || raw;
  }

  function readLang() {
    try {
      const raw = localStorage.getItem(LANG_KEY);
      return raw ? normalizeLang(raw) : "";
    } catch {
      return "";
    }
  }

  function saveLang(lang) {
    try {
      localStorage.setItem(LANG_KEY, normalizeLang(lang));
    } catch {
      /* Storage may be unavailable in private windows. */
    }
  }

  // Overview page: search, category chips and consumer filter.
  const directory = document.querySelector("#directory");
  if (directory) {
    const search = document.querySelector("#core-search");
    const select = document.querySelector("#consumer");
    const count = document.querySelector("#count");
    const empty = document.querySelector("#empty-state");
    const clearBtn = document.querySelector("#clear-filters");
    const cards = [...directory.querySelectorAll(".module")];
    const chips = [...document.querySelectorAll("[data-category].chip")];
    let activeCategory = "";

    function syncFromUrl() {
      const params = new URL(location.href).searchParams;
      const consumer = params.get("consumer") || "";
      select.value = consumer;
      if (select.selectedIndex < 0) {
        select.selectedIndex = 0;
      }
      const cat = params.get("category") || "";
      activeCategory = chips.some((c) => c.dataset.category === cat) ? cat : "";
      const q = params.get("q");
      if (q !== null && search.value !== q) {
        search.value = q;
      }
      applyFilter();
    }

    function applyFilter() {
      const query = search.value.trim().toLowerCase();
      const terms = query ? query.split(/\s+/) : [];
      const consumer = select.value;
      for (const chip of chips) {
        chip.classList.toggle("active", chip.dataset.category === activeCategory);
      }
      let visible = 0;
      for (const card of cards) {
        const matchConsumer =
          !consumer || card.dataset.consumers.split(" ").includes(consumer);
        const matchCategory =
          !activeCategory || card.dataset.category === activeCategory;
        const blob = card.dataset.search || "";
        const matchQuery = terms.every((term) => blob.includes(term));
        card.hidden = !(matchConsumer && matchCategory && matchQuery);
        if (!card.hidden) {
          visible++;
        }
      }
      count.textContent = `${visible} ${visible === 1 ? "module" : "modules"}`;
      if (empty) {
        empty.hidden = visible > 0;
      }
    }

    function pushUrl() {
      const url = new URL(location.href);
      if (select.value) {
        url.searchParams.set("consumer", select.value);
      } else {
        url.searchParams.delete("consumer");
      }
      if (activeCategory) {
        url.searchParams.set("category", activeCategory);
      } else {
        url.searchParams.delete("category");
      }
      history.replaceState(null, "", url);
    }

    search.addEventListener("input", applyFilter);
    select.addEventListener("change", () => {
      pushUrl();
      applyFilter();
    });
    for (const chip of chips) {
      chip.addEventListener("click", () => {
        activeCategory = chip.dataset.category;
        pushUrl();
        applyFilter();
      });
    }
    if (clearBtn) {
      clearBtn.addEventListener("click", () => {
        search.value = "";
        select.value = "";
        activeCategory = "";
        pushUrl();
        applyFilter();
        search.focus();
      });
    }
    document.addEventListener("keydown", (event) => {
      if (
        event.key === "/" &&
        !event.ctrlKey &&
        !event.altKey &&
        !event.metaKey &&
        !event.target.matches("input,textarea,select")
      ) {
        event.preventDefault();
        search.focus();
      }
    });
    window.addEventListener("popstate", syncFromUrl);
    window.addEventListener("pageshow", syncFromUrl);
    syncFromUrl();
  }

  // Detail page: six-language workbench tabs with localStorage persistence + copy button.
  const workbenches = [...document.querySelectorAll(".workbench")];
  const syncers = [];
  for (const workbench of workbenches) {
    const tabs = [...workbench.querySelectorAll('[role="tab"]')];
    if (!tabs.length) {
      continue;
    }
    const copyBtn = workbench.querySelector("[data-copy]");
    const sourceLink = workbench.querySelector("[data-source-link]");
    const runCmd = workbench.querySelector("[data-run-cmd]");
    const noteEl = workbench.querySelector("[data-lang-note]");
    let activeTab = tabs[0];
    let copyTimer;

    function selectTab(tab, persist) {
      clearTimeout(copyTimer);
      activeTab = tab;
      for (const item of tabs) {
        const selected = item === tab;
        item.setAttribute("aria-selected", String(selected));
        item.tabIndex = selected ? 0 : -1;
        const panel = document.getElementById(item.getAttribute("aria-controls"));
        if (panel) {
          panel.hidden = !selected;
        }
      }
      if (sourceLink && tab.dataset.source) {
        sourceLink.href = tab.dataset.source;
      }
      if (runCmd && tab.dataset.command) {
        runCmd.textContent = tab.dataset.command;
        if (window.Prism) {
          window.Prism.highlightElement(runCmd);
        }
      }
      if (noteEl) {
        const note = tab.dataset.note || "";
        noteEl.textContent = note;
        noteEl.hidden = !note;
      }
      if (copyBtn) {
        copyBtn.textContent = "Copy";
      }
      if (persist) {
        tab.scrollIntoView({ block: "nearest", inline: "nearest" });
        if (tab.dataset.lang) {
          const normalized = normalizeLang(tab.dataset.lang);
          saveLang(normalized);
          for (const sync of syncers) {
            sync(normalized, workbench);
          }
        }
      }
    }

    syncers.push((lang, origin) => {
      if (origin === workbench) {
        return;
      }
      const match = tabs.find((tab) => normalizeLang(tab.dataset.lang) === lang);
      if (match) {
        selectTab(match, false);
      }
    });

    for (const [index, tab] of tabs.entries()) {
      tab.addEventListener("click", () => selectTab(tab, true));
      tab.addEventListener("keydown", (event) => {
        const map = {
          ArrowRight: index + 1,
          ArrowLeft: index - 1,
          Home: 0,
          End: tabs.length - 1
        };
        const targetIndex = map[event.key];
        if (targetIndex === undefined) {
          return;
        }
        event.preventDefault();
        const next = tabs[(targetIndex + tabs.length) % tabs.length];
        next.focus();
        selectTab(next, true);
      });
    }

    const saved = readLang();
    const initial =
      (saved && tabs.find((tab) => normalizeLang(tab.dataset.lang) === saved)) ||
      tabs[0];
    selectTab(initial, false);

    if (copyBtn) {
      copyBtn.addEventListener("click", async () => {
        const panel = document.getElementById(activeTab.getAttribute("aria-controls"));
        if (!panel) {
          return;
        }
        try {
          await navigator.clipboard.writeText(panel.textContent || "");
          copyBtn.textContent = "Copied";
        } catch {
          copyBtn.textContent = "Copy failed";
        }
        clearTimeout(copyTimer);
        copyTimer = setTimeout(() => {
          copyBtn.textContent = "Copy";
        }, 1600);
      });
    }
  }

  // Detail page: API filter and expand/collapse all toggle.
  const apiFilter = document.querySelector("#api-filter");
  const apiToggle = document.querySelector("#api-toggle");
  const apiEntries = [...document.querySelectorAll("#api .entry")];
  if (apiFilter && apiEntries.length) {
    apiFilter.addEventListener("input", () => {
      const q = apiFilter.value.trim().toLowerCase();
      for (const entry of apiEntries) {
        const blob = entry.dataset.apiSearch || "";
        entry.hidden = !!q && !blob.includes(q);
      }
    });
  }
  if (apiToggle && apiEntries.length) {
    function syncToggle() {
      const allOpen = apiEntries.every((e) => e.open);
      apiToggle.textContent = allOpen ? "Collapse all" : "Expand all";
    }
    apiToggle.addEventListener("click", () => {
      const open = !apiEntries.every((e) => e.open);
      for (const entry of apiEntries) {
        entry.open = open;
      }
      syncToggle();
    });
    for (const entry of apiEntries) {
      entry.addEventListener("toggle", syncToggle);
    }
    syncToggle();
  }
})();
