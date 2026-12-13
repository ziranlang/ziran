"use strict";

const byId = (id) => document.getElementById(id);

function navigation() {
  const nav = document.querySelector("nav");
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
  frame.title = document.querySelector("h1").textContent + " live preview";
  const status = stage.querySelector('[role="status"]');
  status.textContent = "Loading preview…";
  status.hidden = false;
  frame.srcdoc = `<!doctype html><html lang="en" id="${stage.dataset.view}">
  <meta charset="utf-8"><style>body{margin:0}</style><body id="${document.documentElement.dataset.mode}"><script type="module">
    try {
      await import(${JSON.stringify(stage.dataset.runtime)});
      window.frameElement?.dispatchEvent(new Event('preview-ready'));
    } catch (error) {
      window.frameElement?.dispatchEvent(new Event('preview-error'));
      console.error(error);
    }
  </script></body></html>`;
  frame.addEventListener("preview-ready", () => {
    const doc = frame.contentDocument;
    configure(doc);
    const view = doc.querySelector("main");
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

function sourceTools() {
  const copy = byId("copy");
  let timer;
  const label = () => (byId("css")?.hidden === false ? "Copy CSS" : "Copy TSX");
  for (const button of document.querySelectorAll("[data-tab]")) {
    button.onclick = () => {
      for (const tab of document.querySelectorAll("[data-tab]")) {
        const selected = tab === button;
        tab.setAttribute("aria-pressed", String(selected));
        byId(tab.dataset.tab).hidden = !selected;
      }
      copy.textContent = label();
    };
  }
  copy.onclick = async () => {
    try {
      await navigator.clipboard.writeText(
        document.querySelector("pre:not([hidden]) code").textContent
      );
      copy.textContent = "Copied";
    } catch {
      copy.textContent = "Copy failed";
    }
    clearTimeout(timer);
    timer = setTimeout(() => {
      copy.textContent = label();
    }, 1600);
  };
}
