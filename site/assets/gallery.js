"use strict";

const byId = (id) => document.getElementById(id);

function navigation() {
  const nav = document.querySelector(".library-nav");
  const drawer = byId("drawer");
  const finder = byId("finder");
  const input = finder.querySelector("input");
  const results = finder.querySelector(".results");
  const links = Array.from(nav.querySelectorAll("details a:not(:first-of-type)"));
  const current = nav.querySelector('[aria-current="page"]');
  const mobile = matchMedia("(max-width: 850px)");
  function placeNav() {
    drawer.close();
    (mobile.matches ? drawer : document.querySelector("aside")).append(nav);
  }
  function reveal() {
    if (current && current.offsetTop > nav.clientHeight - 50) {
      nav.scrollTop = current.offsetTop - nav.clientHeight / 2;
    }
  }
  placeNav();
  reveal();
  mobile.addEventListener("change", placeNav);
  byId("menu").onclick = () => {
    drawer.showModal();
    reveal();
  };
  for (const dialog of [drawer, finder]) {
    dialog.addEventListener("click", (event) => {
      if (event.target === dialog) {
        dialog.close();
      }
    });
  }
  function search() {
    const term = input.value.toLowerCase().replace(/[\s-]+/g, "");
    function rank(link) {
      const names = [
        link.textContent.toLowerCase().replace(/\s+/g, ""),
        link.pathname.split("/").pop().replaceAll("-", "")
      ];
      if (names.includes(term)) {
        return 0;
      }
      if (names.some((name) => name.startsWith(term))) {
        return 1;
      }
      if (names.some((name) => name.includes(term))) {
        return 2;
      }
      return 3;
    }
    const found = links
      .filter((link) => rank(link) < 3)
      .sort((a, b) => rank(a) - rank(b));
    results.replaceChildren(
      ...found.map((link) => {
        const result = link.cloneNode(true);
        const category = document.createElement("small");
        category.textContent = link
          .closest("details")
          .querySelector("summary").textContent;
        result.append(category);
        return result;
      })
    );
    results.scrollTop = 0;
    finder.querySelector("p").hidden = found.length > 0;
  }
  byId("find").onclick = () => {
    input.value = "";
    search();
    finder.showModal();
    input.focus();
  };
  input.addEventListener("input", search);
  input.addEventListener("keydown", (event) => {
    if (event.key === "Enter") {
      event.preventDefault();
      results.firstElementChild?.click();
    }
  });
  finder.addEventListener("keydown", (event) => {
    if (event.key === "ArrowDown" || event.key === "ArrowUp") {
      event.preventDefault();
      const active = document.activeElement;
      const next =
        event.key === "ArrowDown"
          ? active === input
            ? results.firstElementChild
            : active.nextElementSibling
          : active.previousElementSibling;
      (next || input).focus();
    }
  });
  document.addEventListener("keydown", (event) => {
    if (
      event.key === "/" &&
      !finder.open &&
      !drawer.open &&
      !event.ctrlKey &&
      !event.altKey &&
      !event.metaKey &&
      !event.target.matches("input,textarea")
    ) {
      event.preventDefault();
      byId("find").click();
    }
  });
}

function mount(stage, configure) {
  const frame = document.createElement("iframe");
  const title = stage.dataset.title ?? document.querySelector("h1").textContent;
  frame.title = title + " live preview";
  const status = stage.querySelector('[role="status"]');
  status.textContent = "Loading preview…";
  status.hidden = false;
  frame.srcdoc = `<!doctype html><html lang="en" id="${stage.dataset.view}">
  <meta charset="utf-8"><style>body{margin:0}</style><body id="${document.documentElement.dataset.theme}"><script type="module">
    try {
      await import(${JSON.stringify(stage.dataset.runtime)});
      window.frameElement?.dispatchEvent(new Event('preview-ready'));
    } catch (error) {
      window.frameElement?.dispatchEvent(new Event('preview-error'));
      console.error(error);
    }
  </script></body></html>`;
  frame.addEventListener("preview-ready", async () => {
    const doc = frame.contentDocument;
    configure(doc);
    // Canvas runtimes paint a window scene; the sizing element is the first
    // laid-out mirror node when the document has no flow content. Mirror
    // nodes appear on the first update, which can land after preview-ready,
    // so wait for one briefly and fall back to the runtime canvas.
    const wanted = stage.dataset.view === "love" ? "canvas" : "main";
    const find = () =>
      doc.querySelector(wanted) ?? doc.querySelector("[data-ziran-node]");
    let view = find();
    for (let tries = 0; !view && tries < 50; tries++) {
      await new Promise((resolve) => setTimeout(resolve, 100));
      // Filtering, changing languages or stopping the demo can detach this frame.
      if (!frame.isConnected) {
        return;
      }
      view = find();
    }
    if (!view) {
      view = doc.querySelector("#ziran-ui");
    }
    if (!view) {
      status.textContent = "Preview failed to load. Select Reset to retry.";
      return;
    }
    const resize = () => {
      frame.style.height = view.offsetHeight + "px";
    };
    new frame.contentWindow.ResizeObserver(resize).observe(view);
    resize();
    status.hidden = true;
    frame.classList.add("ready");
  });
  frame.addEventListener("preview-error", () => {
    status.textContent = "Preview failed to load. Select Reset to retry.";
  });
  stage.querySelector("iframe")?.remove();
  stage.append(frame);
}

function previewTools(stage, configure) {
  const panel = stage.closest(".stage");
  if (panel && document.fullscreenEnabled) {
    const expand = document.createElement("button");
    expand.type = "button";
    expand.className = "plain";
    expand.textContent = "Full screen";
    expand.addEventListener("click", async () => {
      try {
        if (document.fullscreenElement === panel) {
          await document.exitFullscreen();
        } else {
          await panel.requestFullscreen();
        }
      } catch {
        expand.textContent = "Full screen unavailable";
      }
    });
    panel.addEventListener("fullscreenchange", () => {
      expand.textContent =
        document.fullscreenElement === panel ? "Exit full screen" : "Full screen";
    });
    panel.querySelector(".tools").append(expand);
  }
  const reset = () => mount(stage, configure);
  byId("reset").onclick = reset;
  if (byId("tsx")) {
    sourceTools((button) => {
      const runtime = button.dataset.runtime;
      if (runtime && runtime !== stage.dataset.runtime) {
        stage.dataset.runtime = runtime;
        reset();
      }
    });
  }
  if (!stage.querySelector("iframe")) {
    reset();
  }
}

function sourceTools(onSelect) {
  const copy = byId("copy");
  const download = byId("download");
  const stylesheet = byId("stylesheet");
  const tabs = [...document.querySelectorAll("[data-tab]")];
  let timer;
  let fileURL;
  let active;
  function select(button, persist = true) {
    clearTimeout(timer);
    active = button;
    for (const tab of tabs) {
      const selected = tab === button;
      tab.setAttribute("aria-selected", String(selected));
      tab.tabIndex = selected ? 0 : -1;
      byId(tab.dataset.tab).hidden = !selected;
    }
    const key = button.dataset.tab;
    const panel = byId(key);
    copy.textContent = "Copy";
    copy.setAttribute(
      "aria-label",
      `Copy ${key === "react" ? "TSX" : button.textContent}`
    );
    if (fileURL) {
      URL.revokeObjectURL(fileURL);
    }
    fileURL = undefined;
    if (key === "css") {
      if (!panel.querySelector(".token")) {
        Prism.highlightElement(panel.firstElementChild);
      }
      download.href = stylesheet.href;
    } else {
      const entry = byId(`${key}-entry`);
      const source = entry ? entry.content.textContent : panel.textContent;
      fileURL = URL.createObjectURL(
        new Blob([source], { type: "text/plain;charset=utf-8" })
      );
      download.href = fileURL;
    }
    download.download = panel.dataset.file;
    download.textContent = `Download ${panel.dataset.file} ↓`;
    if (stylesheet) {
      stylesheet.hidden = key === "css";
      byId("entry-note").hidden = key === "css" || key === "react";
    }
    if (byId("entry-file")) {
      byId("entry-file").textContent = panel.dataset.file;
    }
    onSelect(button);
    if (persist && ["tsx", "js", "lua", "c"].includes(key)) {
      try {
        localStorage.setItem("ziran-example-language", key);
      } catch {
        /* Tabs also work without storage. */
      }
    }
  }
  for (const [index, button] of tabs.entries()) {
    button.onclick = () => select(button);
    button.onkeydown = (event) => {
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
      select(target);
    };
  }
  let preferred;
  try {
    preferred = localStorage.getItem("ziran-example-language");
  } catch {
    /* No saved preference. */
  }
  if (preferred === "ts") {
    preferred = "tsx";
  }
  select(tabs.find((tab) => tab.dataset.tab === preferred) ?? tabs[0], false);
  copy.onclick = async () => {
    const button = active;
    try {
      await navigator.clipboard.writeText(byId(button.dataset.tab).textContent);
      if (active !== button) {
        return;
      }
      copy.textContent = "Copied";
    } catch {
      if (active !== button) {
        return;
      }
      copy.textContent = "Copy failed";
    }
    clearTimeout(timer);
    timer = setTimeout(() => {
      copy.textContent = "Copy";
    }, 1600);
  };
}
