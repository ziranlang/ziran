(() => {
  const select = document.querySelector("#consumer");
  const count = document.querySelector("#count");
  const cards = [...document.querySelectorAll("[data-consumers]")];
  function show() {
    const consumer = new URL(location.href).searchParams.get("consumer");
    select.value = consumer || "";
    if (select.selectedIndex < 0) {
      select.selectedIndex = 0;
    }
    let visible = 0;
    for (const card of cards) {
      card.hidden =
        !!select.value && !card.dataset.consumers.split(" ").includes(select.value);
      if (!card.hidden) {
        visible++;
      }
    }
    count.textContent = `${visible} ${visible === 1 ? "module" : "modules"}`;
  }
  select.addEventListener("change", () => {
    const url = new URL(location.href);
    if (select.value) {
      url.searchParams.set("consumer", select.value);
    } else {
      url.searchParams.delete("consumer");
    }
    history.pushState(null, "", url);
    show();
  });
  window.addEventListener("popstate", show);
  window.addEventListener("pageshow", show);
  function openPackage() {
    const target = document.getElementById(location.hash.slice(1));
    if (target?.matches(".packages details")) {
      target.open = true;
    }
  }
  window.addEventListener("hashchange", openPackage);
  openPackage();
  show();
  select.closest(".selection").hidden = false;
})();
