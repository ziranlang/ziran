// ZX01 specification page: byte views, diagram and record cross-highlighting.
(() => {
  // Printing expands every section so no content hides behind a closed details.
  const openStates = [];
  window.addEventListener("beforeprint", () => {
    openStates.length = 0;
    for (const item of document.querySelectorAll("details")) {
      openStates.push(item.open);
      item.open = true;
    }
  });
  window.addEventListener("afterprint", () => {
    const items = document.querySelectorAll("details");
    for (let index = 0; index < items.length; index++) {
      items[index].open = openStates[index];
    }
  });

  // Each byte view scopes its own words and detail line; words, chips and
  // diagram segments only partner within the same image (data-image).
  const segments = [...document.querySelectorAll(".zx01-seg, .zx01-node")];
  const chips = [...document.querySelectorAll(".zx01-chip")];
  const views = [...document.querySelectorAll(".zx01-hex")].map((hex) => ({
    hex,
    words: [...hex.querySelectorAll(".zx01-w")],
    detail: document.getElementById(hex.dataset.detail ?? "zx01-detail")
  }));
  const allWords = views.flatMap((view) => view.words);
  const viewOf = new Map(
    views.flatMap((view) => view.words.map((word) => [word, view]))
  );
  const detailOf = (el) =>
    views.find((view) => view.hex.dataset.image === el.dataset.image)?.detail;
  const matches = (a, b) => a.dataset.image === b.dataset.image;
  const recordLabel = (word) =>
    chips.find((chip) => chip.dataset.r === word.dataset.r && matches(chip, word))
      ?.textContent ?? word.dataset.r;
  const byTable = (el) => ({
    words: allWords.filter(
      (word) => word.dataset.t === el.dataset.t && matches(word, el)
    ),
    segments: segments.filter(
      (segment) => segment.dataset.t === el.dataset.t && matches(segment, el)
    )
  });
  const byRecord = (el) => ({
    words: allWords.filter(
      (word) => word.dataset.r === el.dataset.r && matches(word, el)
    ),
    chips: chips.filter((chip) => chip.dataset.r === el.dataset.r && matches(chip, el))
  });
  let pinned = null;

  function clearMarks() {
    for (const item of document.querySelectorAll(".lit")) {
      item.classList.remove("lit");
    }
  }

  const describe = (word) => {
    const rid = word.dataset.r;
    const record = /(-count|^header$|^entry$)/.test(rid)
      ? ""
      : ` · ${recordLabel(word)}`;
    const detail = viewOf.get(word)?.detail;
    if (detail) {
      detail.textContent = `${word.dataset.o} · ${word.dataset.t} — ${word.dataset.v}${record}`;
    }
  };

  function scrollIntoView(view, word) {
    view.hex.scrollTo({
      top: word.offsetTop - view.hex.clientHeight / 2 + word.offsetHeight,
      behavior: "smooth"
    });
  }

  function show(word) {
    clearMarks();
    word.classList.add("lit");
    for (const segment of byTable(word).segments) {
      segment.classList.add("lit");
    }
    for (const chip of byRecord(word).chips) {
      chip.classList.add("lit");
    }
    describe(word);
  }

  function pin(word) {
    if (pinned) {
      pinned.classList.remove("sel");
      pinned.setAttribute("aria-pressed", "false");
    }
    pinned = pinned === word ? null : word;
    if (pinned) {
      pinned.classList.add("sel");
      pinned.setAttribute("aria-pressed", "true");
      describe(pinned);
    } else {
      const view = viewOf.get(word);
      if (view?.detail) {
        view.detail.textContent = "Select a word, diagram segment or record.";
      }
    }
  }

  for (const view of views) {
    for (const word of view.words) {
      word.addEventListener("mouseenter", () => show(word));
      word.addEventListener("focus", () => show(word));
      word.addEventListener("mouseleave", () => (pinned ? show(pinned) : clearMarks()));
      word.addEventListener("blur", () => (pinned ? show(pinned) : clearMarks()));
      word.addEventListener("click", () => pin(word));
      word.addEventListener("keydown", (event) => {
        const at = view.words.indexOf(word);
        const moves = {
          ArrowRight: 1,
          ArrowLeft: -1,
          ArrowDown: 4,
          ArrowUp: -4,
          Home: -at,
          End: view.words.length - 1 - at
        };
        if (!(event.key in moves)) {
          return;
        }
        event.preventDefault();
        const next =
          view.words[
            Math.min(view.words.length - 1, Math.max(0, at + moves[event.key]))
          ];
        word.tabIndex = -1;
        next.tabIndex = 0;
        next.focus();
      });
    }
    if (view.words.length) {
      for (const word of view.words) {
        word.tabIndex = -1;
      }
      view.words[0].tabIndex = 0;
      view.hex.addEventListener("keydown", (event) => {
        if (event.key !== "Escape" || !pinned) {
          return;
        }
        const word = pinned;
        pin(word);
        word.focus();
      });
    }
  }

  for (const segment of segments) {
    segment.addEventListener("keydown", (event) => {
      if (event.key === "Enter" || event.key === " ") {
        event.preventDefault();
        segment.dispatchEvent(new Event("click"));
      }
    });
    const light = () => {
      clearMarks();
      for (const item of byTable(segment).segments) {
        item.classList.add("lit");
      }
      for (const item of byTable(segment).words) {
        item.classList.add("lit");
      }
      const detail = detailOf(segment);
      if (detail) {
        detail.textContent = `${segment.getAttribute("aria-label")}`;
      }
    };
    const dim = () => (pinned ? show(pinned) : clearMarks());
    segment.addEventListener("mouseenter", light);
    segment.addEventListener("focus", light);
    segment.addEventListener("mouseleave", dim);
    segment.addEventListener("blur", dim);
    segment.addEventListener("click", () => {
      const first = byTable(segment).words[0];
      const view = first && viewOf.get(first);
      if (view) {
        scrollIntoView(view, first);
      }
    });
  }

  for (const chip of chips) {
    const rid = chip.dataset.r;
    const light = () => {
      clearMarks();
      for (const item of byRecord(chip).chips) {
        item.classList.add("lit");
      }
      for (const item of byRecord(chip).words) {
        item.classList.add("lit");
      }
      const first = byRecord(chip).words[0];
      if (first) {
        for (const segment of byTable(first).segments) {
          segment.classList.add("lit");
        }
      }
      const detail = detailOf(chip);
      if (detail) {
        detail.textContent = `${chip.textContent} — ${rid}`;
      }
    };
    const dim = () => (pinned ? show(pinned) : clearMarks());
    chip.addEventListener("mouseenter", light);
    chip.addEventListener("focus", light);
    chip.addEventListener("mouseleave", dim);
    chip.addEventListener("blur", dim);
    chip.addEventListener("click", () => {
      const first = byRecord(chip).words[0];
      const view = first && viewOf.get(first);
      if (view) {
        scrollIntoView(view, first);
      }
    });
  }

  const query = document.getElementById("zx01-ops-q");
  const count = document.querySelector(".zx01-ops-count");
  const rows = query ? [...document.querySelectorAll(".zx01-ops tbody tr")] : [];
  if (query && count) {
    const filter = () => {
      const needle = query.value.trim().toLowerCase();
      let shown = 0;
      for (const row of rows) {
        const hit = !needle || row.dataset.k.includes(needle);
        row.hidden = !hit;
        shown += hit;
      }
      count.textContent = `${shown} of ${rows.length} operations`;
    };
    query.addEventListener("input", filter);
    filter();
  }
  // A link per field keeps the whole annotated file readable without scripting.
  const lab = document.querySelector(".zx-lab");
  const fields = [...lab.querySelectorAll("li")];
  const panel = lab.querySelector(".zx-step");
  const [back, next] = panel.querySelectorAll("button");
  const map = document.querySelector(".zx-map");
  const stripes = [...map.querySelectorAll("[data-offset]")];
  let current = 0;
  function select(index) {
    current = index;
    const item = fields[index];
    map.querySelector("[aria-current]")?.removeAttribute("aria-current");
    map.querySelector(".is-selected")?.classList.remove("is-selected");
    stripes[index].classList.add("is-selected");
    stripes[index].closest("a").setAttribute("aria-current", "location");
    for (const field of fields) {
      field.querySelector("a").tabIndex = field === item ? 0 : -1;
      field.querySelector("a").removeAttribute("aria-current");
    }
    item.querySelector("a").setAttribute("aria-current", "step");
    panel.querySelector("small").textContent =
      `Step ${index + 1} of ${fields.length} · Byte ${item.id.slice(5)}`;
    panel.querySelector("h3").textContent = item
      .querySelector("small")
      .textContent.split(" · ")
      .slice(1)
      .join(" · ");
    const bytes = item.querySelector("code").textContent.split(" ");
    panel.querySelector(".zx-digits").replaceChildren(
      ...bytes.map((byte) => {
        const tile = document.createElement("code");
        tile.textContent = byte;
        const label = document.createElement("small");
        const value = parseInt(byte, 16);
        label.textContent = index === 0 ? String.fromCharCode(value) : String(value);
        tile.append(label);
        return tile;
      })
    );
    panel.querySelector(".zx-key").textContent =
      index === 0 ? "Hex above · letters below" : "Hex above · decimal bytes below";
    panel.querySelector("p").textContent = item.querySelector("p").textContent;
    panel
      .querySelector(".zx-digits")
      .setAttribute("aria-label", index === 0 ? "Hex to letters" : "Hex to decimal");
    back.disabled = index === 0;
    next.disabled = index === fields.length - 1;
    const list = item.parentElement;
    list.scrollTop = item.offsetTop - (list.clientHeight - item.clientHeight) / 2;
  }
  function move(index, focus) {
    select(Math.max(0, Math.min(fields.length - 1, index)));
    history.replaceState(null, "", "#" + fields[current].id);
    if (focus) {
      fields[current].querySelector("a").focus({ preventScroll: true });
    }
  }
  // Keep the map and explanation together when exploring a group, including
  // repeated activation of the current hash. Modified clicks remain real links.
  map.addEventListener("click", (event) => {
    const group = event.target.closest("a");
    if (!group || event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) {
      return;
    }
    event.preventDefault();
    const stripe =
      event.target.closest("[data-offset]") || group.querySelector("[data-offset]");
    move(stripes.indexOf(stripe), false);
  });
  map.addEventListener("keydown", (event) => {
    if (event.altKey || event.ctrlKey || event.metaKey) {
      return;
    }
    const positions = {
      ArrowLeft: current - 1,
      ArrowRight: current + 1,
      Home: 0,
      End: fields.length - 1
    };
    if (!Object.hasOwn(positions, event.key)) {
      return;
    }
    event.preventDefault();
    move(positions[event.key], false);
    map.querySelector("[aria-current]").focus({ preventScroll: true });
  });
  back.onclick = () => move(current - 1, false);
  next.onclick = () => move(current + 1, false);
  fields.forEach((field, index) => {
    field.querySelector("a").onclick = (event) => {
      if (event.ctrlKey || event.metaKey || event.shiftKey) {
        return;
      }
      event.preventDefault();
      move(index, true);
    };
    field.onkeydown = (event) => {
      const columns = fields.filter(
        (entry) => entry.offsetTop === fields[0].offsetTop
      ).length;
      const to = {
        Home: 0,
        End: fields.length - 1,
        ArrowLeft: index - 1,
        ArrowRight: index + 1,
        ArrowUp: index - columns,
        ArrowDown: index + columns
      };
      if (event.key in to) {
        event.preventDefault();
        move(to[event.key], true);
      }
    };
  });
  panel.hidden = false;
  lab.classList.add("is-ready");
  select(0);

  const index = document.querySelector(".zx-index");
  const search = index.querySelector("input");
  const links = [...index.querySelectorAll("a")];
  const text = links.map((link) => {
    let node = document.getElementById(link.hash.slice(1));
    let copy = node.textContent;
    if (!/^H[1-6]$/.test(node.tagName)) {
      return copy.toLowerCase();
    }
    while ((node = node.nextElementSibling) && !/^H[1-6]$/.test(node.tagName)) {
      copy += " " + node.textContent;
    }
    return copy.toLowerCase();
  });
  search.addEventListener("input", () => {
    const needle = search.value.trim().toLowerCase();
    links.forEach((link, i) => (link.hidden = !text[i].includes(needle)));
    index.querySelector("p").textContent =
      `${links.filter((link) => !link.hidden).length} matching sections`;
  });
  index.addEventListener("click", (event) => {
    if (event.target.closest("a")) {
      index.open = false;
    }
  });
  // The ordinary fragment links and chapter titles also work in exported HTML.
  const route = document.querySelector(".zx-route");
  const tabs = [...route.querySelectorAll("a")];
  const panels = tabs.map((tab) =>
    document.getElementById(tab.getAttribute("aria-controls"))
  );
  route.setAttribute("role", "tablist");
  tabs.forEach((tab, i) => {
    tab.setAttribute("role", "tab");
    panels[i].setAttribute("role", "tabpanel");
    panels[i].tabIndex = 0;
    tab.addEventListener("keydown", (event) => {
      if (event.altKey || event.ctrlKey || event.metaKey) {
        return;
      }
      const next = {
        ArrowLeft: i - 1,
        ArrowRight: i + 1,
        Home: 0,
        End: tabs.length - 1
      };
      if (event.key === " ") {
        event.preventDefault();
        tab.click();
      } else if (Object.hasOwn(next, event.key)) {
        event.preventDefault();
        const other = tabs[(next[event.key] + tabs.length) % tabs.length];
        other.focus({ preventScroll: true });
        other.click();
      }
    });
  });

  // Keep the two long technical chapters scannable. The print source stays expanded.
  for (const book of document.querySelectorAll(
    "#image, #reference, #audit, #integration"
  )) {
    for (const heading of book.querySelectorAll(":scope > h3")) {
      const details = document.createElement("details");
      const summary = document.createElement("summary");
      const body = document.createElement("div");
      details.className = "zx-topic";
      body.className = "zx-topic-body";
      heading.before(details);
      details.append(summary, body);
      summary.append(heading);
      while (details.nextSibling && details.nextSibling.nodeName !== "H3") {
        body.append(details.nextSibling);
      }
    }
  }
  const peerLinks = [...document.querySelectorAll(".zx-comparison a")];
  const peers = peerLinks.map((link) => {
    const heading = document.getElementById(link.hash.slice(1));
    const section = document.createElement("section");
    section.className = "zx-match";
    section.setAttribute("aria-labelledby", heading.id);
    heading.before(section);
    section.append(heading);
    while (section.nextSibling && section.nextSibling.nodeName !== "H3") {
      section.append(section.nextSibling);
    }
    const backLink = document.createElement("a");
    backLink.href = "#compare";
    backLink.className = "zx-compare-back";
    backLink.textContent = "↑ All six machines";
    section.append(backLink);
    return section;
  });
  function navigate() {
    const target = document.getElementById(location.hash.slice(1));
    const active =
      target?.closest(".zx-panel") ??
      (location.hash ? panels.find((panel) => !panel.hidden) : panels[0]);
    tabs.forEach((tab, i) => {
      const selected = panels[i] === active;
      panels[i].hidden = !selected;
      tab.tabIndex = selected ? 0 : -1;
      tab.setAttribute("aria-selected", String(selected));
    });
    const peer = target?.closest(".zx-match") ?? peers[1];
    peers.forEach((section, i) => {
      section.hidden = section !== peer;
      if (section === peer) {
        peerLinks[i].setAttribute("aria-current", "location");
      } else {
        peerLinks[i].removeAttribute("aria-current");
      }
    });
    if (!target) {
      return;
    }
    const topic = target.closest(".zx-topic");
    if (topic) {
      topic.open = true;
    }
    if (fields.includes(target)) {
      select(fields.indexOf(target));
      target.querySelector("a").focus({ preventScroll: true });
      lab.scrollIntoView({ block: "center" });
    } else if (target.matches(".zx01-ops tr")) {
      query.value = "";
      query.dispatchEvent(new Event("input"));
      target.scrollIntoView({ block: "center" });
    } else if (target.closest(".zx-panel")) {
      if (tabs.some((tab) => tab.hash === location.hash)) {
        window.scrollTo(0, 0);
      } else {
        target.scrollIntoView({ block: "start" });
      }
    }
  }
  document.addEventListener("click", (event) => {
    const anchor = event.target.closest('a[href^="#"]');
    if (
      anchor &&
      !event.defaultPrevented &&
      !event.metaKey &&
      !event.ctrlKey &&
      !event.shiftKey &&
      !event.altKey &&
      anchor.hash === location.hash
    ) {
      event.preventDefault();
      navigate();
    }
  });
  window.addEventListener("hashchange", navigate);
  window.addEventListener("load", navigate);
  navigate();
})();
"use strict";
(() => {
  // print.ts
  var dialog = document.querySelector("#zx-print-dialog");
  var editions = dialog.querySelector("#zx-edition");
  var preview = dialog.querySelector("img");
  var link = dialog.querySelector(".zx-controls a");
  var parts = dialog.querySelector("#zx-booklet-parts");
  var [previous, following] = dialog.querySelectorAll(".zx-preview button");
  var index = 1;
  function updatePreview() {
    const choice = dialog.querySelector("input:checked");
    const booklet = choice.value === "booklet";
    const edition = JSON.parse(editions.selectedOptions[0].dataset.edition);
    const count = edition.pages[choice.value];
    parts.hidden = !booklet || edition.map.sheets === 1;
    link.href = `${edition.path}zx01-${choice.value}.pdf`;
    const files = ["cover", "fronts", "backs"];
    parts.querySelectorAll("a").forEach((item, i) => {
      if (parts.hidden) item.removeAttribute("href");
      else item.href = `${edition.path}zx01-booklet-${files[i]}.pdf`;
    });
    link.textContent = booklet ? "Save full PDF" : "Save PDF";
    preview.src = `${edition.previews}${choice.value}-${index}.jpg`;
    preview.alt = booklet ? `Printed side ${index}` : `Page ${index}`;
    dialog.querySelector("output").textContent = `${preview.alt} of ${count}`;
    dialog.querySelector("#zx-hint").textContent = booklet ? "Print at actual size on both sides. Flip on the short edge, stack the sheets and fold down the middle." : "One page per side. Choose " + (choice.value === "a5" ? "A5" : "A4") + " paper and portrait orientation.";
    if (booklet) {
      const map = edition.map;
      const inside = map.sheets - 1;
      for (const caption of parts.querySelectorAll("a:not(:first-child) small")) {
        caption.textContent = `${inside} inside ${inside === 1 ? "sheet" : "sheets"}`;
      }
      const side = index % 2 ? "Front" : "Back";
      const pages = map.sides[index - 1].map((page) => page ?? "blank");
      preview.alt = `${side} \xB7 Left ${pages[0]}, right ${pages[1]}`;
      dialog.querySelector("output").textContent = `Sheet ${Math.ceil(index / 2)} of ${map.sheets} \xB7 ${side}`;
      if (map.blanks) {
        dialog.querySelector("#zx-hint").textContent += ` Keep ${map.blanks} blank ${map.blanks === 1 ? "page" : "pages"} for folding.`;
      }
    }
    previous.disabled = index === 1;
    following.disabled = index === count;
  }
  document.querySelector("#zx-print").onclick = () => {
    const active = document.querySelector('.zx-route [aria-selected="true"]');
    const hash = location.hash.slice(1);
    const pair = [...editions.options].find((o) => o.value === hash && hash.startsWith("compare-"));
    editions.value = pair?.value ?? active.id.slice(4);
    index = 1;
    updatePreview();
    dialog.showModal();
    dialog.querySelector("input:checked").focus();
  };
  dialog.onchange = () => {
    index = 1;
    updatePreview();
  };
  previous.onclick = () => {
    index--;
    updatePreview();
  };
  following.onclick = () => {
    index++;
    updatePreview();
  };
  dialog.querySelector(".zx-controls button").onclick = () => {
    const frame = document.createElement("iframe");
    frame.title = "Print PDF";
    frame.className = "zx-print-frame";
    frame.onload = () => frame.contentWindow.print();
    frame.src = link.href;
    document.querySelector(".zx-print-frame")?.remove();
    document.body.append(frame);
  };
})();
