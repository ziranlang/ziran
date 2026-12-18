// ZX01 specification page: byte view, diagram and record cross-highlighting.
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
    for (let index = 0; index < items.length; index++) items[index].open = openStates[index];
  });

  const hex = document.getElementById("zx01-hex");
  const detail = document.getElementById("zx01-detail");
  if (!hex || !detail) return;
  const words = [...hex.querySelectorAll(".zx01-w")];
  const segments = [...document.querySelectorAll(".zx01-seg, .zx01-node")];
  const chips = [...document.querySelectorAll(".zx01-chip")];
  const defaultDetail = detail.textContent;
  let pinned = null;

  const recordLabel = (rid) =>
    chips.find((chip) => chip.dataset.r === rid)?.textContent ?? rid;
  const byTable = (table) => ({
    words: words.filter((word) => word.dataset.t === table),
    segments: segments.filter((segment) => segment.dataset.t === table)
  });
  const byRecord = (rid) => ({
    words: words.filter((word) => word.dataset.r === rid),
    chips: chips.filter((chip) => chip.dataset.r === rid)
  });

  function clearMarks() {
    for (const item of document.querySelectorAll(".lit")) item.classList.remove("lit");
  }

  const describe = (word) => {
    const rid = word.dataset.r;
    const record = /(-count|^header$|^entry$)/.test(rid)
      ? ""
      : ` · ${recordLabel(rid)}`;
    detail.textContent = `${word.dataset.o} · ${word.dataset.t} — ${word.dataset.v}${record}`;
  };

  function scrollIntoView(word) {
    hex.scrollTo({
      top: word.offsetTop - hex.clientHeight / 2 + word.offsetHeight,
      behavior: "smooth"
    });
  }

  function show(word) {
    clearMarks();
    word.classList.add("lit");
    for (const segment of byTable(word.dataset.t).segments)
      segment.classList.add("lit");
    for (const chip of byRecord(word.dataset.r).chips) chip.classList.add("lit");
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
      detail.textContent = defaultDetail;
    }
  }

  for (const word of words) {
    word.addEventListener("mouseenter", () => show(word));
    word.addEventListener("focus", () => show(word));
    word.addEventListener("mouseleave", () => (pinned ? show(pinned) : clearMarks()));
    word.addEventListener("blur", () => (pinned ? show(pinned) : clearMarks()));
    word.addEventListener("click", () => pin(word));
    word.addEventListener("keydown", (event) => {
      const at = words.indexOf(word);
      const moves = {
        ArrowRight: 1,
        ArrowLeft: -1,
        ArrowDown: 4,
        ArrowUp: -4,
        Home: -at,
        End: words.length - 1 - at
      };
      if (!(event.key in moves)) return;
      event.preventDefault();
      const next =
        words[Math.min(words.length - 1, Math.max(0, at + moves[event.key]))];
      next.focus();
    });
  }
  if (words.length) {
    for (const word of words) word.tabIndex = -1;
    words[0].tabIndex = 0;
    hex.addEventListener("keydown", (event) => {
      if (event.key !== "Escape" || !pinned) return;
      const word = pinned;
      pin(word);
      word.focus();
    });
  }

  for (const segment of segments) {
    const table = segment.dataset.t;
    const light = () => {
      clearMarks();
      for (const item of byTable(table).segments) item.classList.add("lit");
      for (const item of byTable(table).words) item.classList.add("lit");
      detail.textContent = `${segment.getAttribute("aria-label")}`;
    };
    const dim = () => (pinned ? show(pinned) : clearMarks());
    segment.addEventListener("mouseenter", light);
    segment.addEventListener("focus", light);
    segment.addEventListener("mouseleave", dim);
    segment.addEventListener("blur", dim);
    segment.addEventListener("click", () => {
      const first = byTable(table).words[0];
      if (first) scrollIntoView(first);
    });
  }

  for (const chip of chips) {
    const rid = chip.dataset.r;
    const light = () => {
      clearMarks();
      for (const item of byRecord(rid).chips) item.classList.add("lit");
      for (const item of byRecord(rid).words) item.classList.add("lit");
      const first = byRecord(rid).words[0];
      if (first)
        for (const segment of byTable(first.dataset.t).segments)
          segment.classList.add("lit");
      detail.textContent = `${chip.textContent} — ${rid}`;
    };
    const dim = () => (pinned ? show(pinned) : clearMarks());
    chip.addEventListener("mouseenter", light);
    chip.addEventListener("focus", light);
    chip.addEventListener("mouseleave", dim);
    chip.addEventListener("blur", dim);
    chip.addEventListener("click", () => {
      const first = byRecord(rid).words[0];
      if (first) scrollIntoView(first);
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
})();
