// Controlled HTML dialogs use the browser's top layer and focus isolation.
export function dialogHost(signal: AbortSignal) {
  const opened: HTMLDialogElement[] = [];
  const returnFocus = new WeakMap<HTMLDialogElement, HTMLElement>();
  let savedOverflow: string | undefined;
  let scrollPosition: { x: number; y: number } | undefined;
  const style = document.createElement("style");
  style.textContent =
    ":where(dialog){background:var(--mui-surface-raised,#ffffff)} :where(dialog)::backdrop{background:transparent} :where(dialog:modal){position:fixed;inset:0;margin:auto;max-width:calc(100vw - 32px);max-height:calc(100dvh - 32px);overflow:auto;box-sizing:border-box}";
  document.head.append(style);
  signal.addEventListener("abort", () => style.remove());
  let dismissedPointer: number | undefined;
  let dismissedClick = false;
  const consume = (event: Event) => {
    event.preventDefault();
    event.stopImmediatePropagation();
  };
  document.addEventListener(
    "pointerdown",
    (event) => {
      if (!event.isPrimary || event.button !== 0) {
        return;
      }
      dismissedPointer = undefined;
      dismissedClick = false;
      const dialog = opened.at(-1);
      if (!dialog) {
        return;
      }
      const target = event.target as Node;
      if (target !== dialog && dialog.contains(target)) {
        return;
      }
      const rect = dialog.getBoundingClientRect();
      if (
        event.clientX >= rect.left &&
        event.clientX < rect.right &&
        event.clientY >= rect.top &&
        event.clientY < rect.bottom
      ) {
        return;
      }
      dismissedPointer = event.pointerId;
      dismissedClick = true;
      consume(event);
      dialog.dispatchEvent(new Event("cancel", { cancelable: true }));
    },
    { capture: true, signal }
  );
  for (const type of ["pointermove", "pointerup", "pointercancel"]) {
    document.addEventListener(
      type,
      (event) => {
        if ((event as PointerEvent).pointerId !== dismissedPointer) {
          return;
        }
        consume(event);
        if (type !== "pointermove") {
          dismissedPointer = undefined;
        }
        if (type === "pointercancel") {
          dismissedClick = false;
        }
      },
      { capture: true, signal }
    );
  }
  for (const type of ["mousedown", "mouseup", "click", "dblclick"]) {
    document.addEventListener(
      type,
      (event) => {
        if (dismissedClick && (event as MouseEvent).detail > 0) {
          consume(event);
        }
      },
      { capture: true, signal }
    );
  }
  document.addEventListener(
    "keydown",
    (event) => {
      const dialog = opened.at(-1);
      if (event.key !== "Tab" || !dialog) {
        return;
      }
      const controls = Array.from(
        dialog.querySelectorAll<HTMLElement>(
          "button,input,select,textarea,a[href],[tabindex]"
        )
      ).filter(
        (element) =>
          element.tabIndex >= 0 &&
          !element.closest("[data-ziran-persistent]") &&
          !element.matches(":disabled") &&
          element.getClientRects().length > 0
      );
      const current = controls.indexOf(document.activeElement as HTMLElement);
      if (
        !controls.length ||
        current < 0 ||
        (event.shiftKey && current === 0) ||
        (!event.shiftKey && current === controls.length - 1)
      ) {
        event.preventDefault();
        (event.shiftKey ? controls.at(-1) : controls[0])?.focus();
      }
    },
    { capture: true, signal }
  );
  return (wanted: HTMLDialogElement[]) => {
    const entering = !opened.length && wanted.length > 0;
    if (entering) {
      scrollPosition = { x: window.scrollX, y: window.scrollY };
    }
    const leaving = opened.length > 0 && !wanted.length;
    for (let i = opened.length - 1; i >= 0; i--) {
      if (!wanted.includes(opened[i])) {
        const dialog = opened[i];
        dialog.close();
        opened.splice(i, 1);
        const target = returnFocus.get(dialog);
        if (target?.isConnected) {
          target.focus({ preventScroll: true });
        }
      }
    }
    for (const dialog of wanted) {
      if (!opened.includes(dialog)) {
        if (document.activeElement instanceof HTMLElement) {
          returnFocus.set(dialog, document.activeElement);
        }
        dialog.removeAttribute("open");
        dialog.showModal();
        opened.push(dialog);
      }
    }
    if (opened.length && savedOverflow === undefined) {
      savedOverflow = document.documentElement.style.overflow;
      document.documentElement.style.overflow = "hidden";
    } else if (!opened.length && savedOverflow !== undefined) {
      document.documentElement.style.overflow = savedOverflow;
      savedOverflow = undefined;
    }
    if ((entering || leaving) && scrollPosition) {
      window.scrollTo(scrollPosition.x, scrollPosition.y);
    }
    if (leaving) {
      scrollPosition = undefined;
    }
    return opened.at(-1);
  };
}
