export interface PopoverSurface {
  element: HTMLElement;
  anchor: string;
  placement: string;
  x?: number;
  y?: number;
  persistent?: boolean;
}
// Manual HTML popovers give controlled components a real browser top layer.
// Placement and close requests follow the same policy as the native host.
export function popoverHost(
  dismiss: (element: HTMLElement) => void,
  signal: AbortSignal
) {
  let opened: PopoverSurface[] = [];
  const restore = new WeakMap<HTMLElement, Element>();
  const homes = new Map<HTMLElement, Comment>();
  let modal: HTMLDialogElement | undefined;
  document.addEventListener(
    "pointerdown",
    (event) => {
      for (const current of [...opened].reverse()) {
        if (current.persistent) {
          continue;
        }
        const target = event.target as Node;
        const anchor = document.getElementById(current.anchor);
        if (current.element.contains(target) || anchor?.contains(target)) {
          return;
        }
        const before = opened.length;
        dismiss(current.element);
        if (opened.length === before) {
          return;
        }
      }
    },
    { capture: true, signal }
  );
  document.addEventListener(
    "keydown",
    (event) => {
      const current = opened.findLast((surface) => !surface.persistent);
      if (event.key !== "Escape" || !current) {
        return;
      }
      event.preventDefault();
      event.stopImmediatePropagation();
      dismiss(current.element);
    },
    { capture: true, signal }
  );
  function place({ element, anchor, placement, x, y }: PopoverSurface) {
    const target = document.getElementById(anchor);
    const positioned = x !== undefined || y !== undefined;
    if (
      positioned &&
      (!Number.isFinite(x) ||
        !Number.isFinite(y) ||
        x < -2147483648 ||
        x > 2147483647 ||
        y < -2147483648 ||
        y > 2147483647)
    ) {
      throw Error("popover coordinates require two finite pixel values");
    }
    if (!positioned && !target) {
      throw Error(`popover ${element.id} has no anchor ${anchor}`);
    }
    const vw = window.innerWidth,
      vh = window.innerHeight;
    const style = element.style,
      margin = !positioned && vw > 16 ? 8 : 0;
    style.position = "fixed";
    style.inset = "auto";
    style.margin = "0";
    style.maxWidth = `${Math.max(1, vw - margin * 2)}px`;
    style.maxHeight = `${vh}px`;
    style.overflow = "auto";
    if (positioned) {
      style.left = `${Math.trunc(x)}px`;
      style.top = `${Math.trunc(y)}px`;
      return;
    }
    const a = target.getBoundingClientRect();
    const rect = element.getBoundingClientRect(),
      above = a.top - 4,
      below = vh - a.bottom - 4;
    let up = placement.startsWith("top");
    if (
      rect.height > (up ? above : below) &&
      (up ? below : above) > (up ? above : below)
    ) {
      up = !up;
    }
    const top = Math.max(
      0,
      Math.min(vh - rect.height, up ? a.top - 4 - rect.height : a.bottom + 4)
    );
    const left = Math.max(
      margin,
      Math.min(
        vw - margin - rect.width,
        placement.endsWith("end") ? a.right - rect.width : a.left
      )
    );
    style.left = `${left}px`;
    style.top = `${top}px`;
  }
  window.addEventListener("resize", () => opened.forEach(place), { signal });
  window.addEventListener("scroll", () => opened.forEach(place), {
    signal,
    passive: true,
    capture: true
  });
  const sync = (wanted: PopoverSurface[], currentModal?: HTMLDialogElement) => {
    if (!wanted.length && !opened.length) {
      return;
    }
    modal = currentModal;
    wanted = wanted.filter(
      (surface) => surface.persistent || !modal || modal.contains(surface.element)
    );
    for (let i = opened.length - 1; i >= 0; i--) {
      if (!wanted.some((surface) => surface.element === opened[i].element)) {
        const element = opened[i].element,
          focused = document.activeElement;
        const shouldRestore = element.contains(focused) || focused === document.body;
        if (element.isConnected && element.matches(":popover-open")) {
          element.hidePopover();
        }
        opened.splice(i, 1);
        const target = restore.get(element);
        if (
          shouldRestore &&
          (target instanceof HTMLElement || target instanceof SVGElement) &&
          target.isConnected &&
          (!modal || modal.contains(target)) &&
          !target.matches(":disabled")
        ) {
          target.focus({ preventScroll: true });
        }
      }
    }
    const next = opened.map((current) =>
      wanted.find((surface) => surface.element === current.element)
    );
    for (const surface of wanted) {
      if (surface.persistent && modal && !modal.contains(surface.element)) {
        const marker = document.createComment("floating layer");
        surface.element.before(marker);
        homes.set(surface.element, marker);
        modal.append(surface.element);
      }
      if (!opened.some((current) => current.element === surface.element)) {
        restore.set(surface.element, document.activeElement);
        next.push(surface);
      }
    }
    opened = next.sort((a, b) => Number(!!a.persistent) - Number(!!b.persistent));
    for (const surface of opened) {
      if (surface.persistent && surface.element.matches(":popover-open")) {
        surface.element.hidePopover();
      }
      if (!surface.element.matches(":popover-open")) {
        surface.element.showPopover();
      }
    }
    opened.forEach(place);
  };
  // Restore logical parents before reconciliation; retain the same live nodes.
  sync.restore = () => {
    for (const [element, marker] of homes) {
      marker.replaceWith(element);
    }
    homes.clear();
  };
  return sync;
}
