// Manual HTML popovers give controlled components a real browser top layer.
// Placement and close requests follow the same policy as the native host.
export function popoverHost(dismiss) {
    let opened = [];
    const restore = new WeakMap();
    let modal;
    document.addEventListener("pointerdown", (event) => {
        for (let attempts = opened.length; attempts > 0 && opened.length; attempts--) {
            const current = opened.at(-1), target = event.target;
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
    }, true);
    document.addEventListener("keydown", (event) => {
        const current = opened.at(-1);
        if (event.key !== "Escape" || !current) {
            return;
        }
        event.preventDefault();
        event.stopImmediatePropagation();
        dismiss(current.element);
    }, true);
    function place({ element, anchor, placement, x, y }) {
        const target = document.getElementById(anchor);
        const positioned = x !== undefined || y !== undefined;
        if (positioned &&
            (!Number.isFinite(x) ||
                !Number.isFinite(y) ||
                x < -2147483648 ||
                x > 2147483647 ||
                y < -2147483648 ||
                y > 2147483647)) {
            throw Error("popover coordinates require two finite pixel values");
        }
        if (!positioned && !target) {
            throw Error(`popover ${element.id} has no anchor ${anchor}`);
        }
        const vw = window.innerWidth, vh = window.innerHeight;
        const style = element.style, margin = vw > 16 ? 8 : 0;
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
        const rect = element.getBoundingClientRect(), above = a.top - 4, below = vh - a.bottom - 4;
        let up = placement.startsWith("top");
        if (rect.height > (up ? above : below) &&
            (up ? below : above) > (up ? above : below)) {
            up = !up;
        }
        const top = Math.max(0, Math.min(vh - rect.height, up ? a.top - 4 - rect.height : a.bottom + 4));
        const left = Math.max(margin, Math.min(vw - margin - rect.width, placement.endsWith("end") ? a.right - rect.width : a.left));
        style.left = `${left}px`;
        style.top = `${top}px`;
    }
    window.addEventListener("resize", () => opened.forEach(place));
    window.addEventListener("scroll", () => opened.forEach(place), {
        passive: true,
        capture: true
    });
    return (wanted, currentModal) => {
        modal = currentModal;
        wanted = wanted.filter((surface) => !modal || modal.contains(surface.element));
        for (let i = opened.length - 1; i >= 0; i--) {
            if (!wanted.some((surface) => surface.element === opened[i].element)) {
                const element = opened[i].element, focused = document.activeElement;
                const shouldRestore = element.contains(focused) || focused === document.body;
                if (element.isConnected && element.matches(":popover-open")) {
                    element.hidePopover();
                }
                opened.splice(i, 1);
                const target = restore.get(element);
                if (shouldRestore &&
                    (target instanceof HTMLElement || target instanceof SVGElement) &&
                    target.isConnected &&
                    (!modal || modal.contains(target)) &&
                    !target.matches(":disabled")) {
                    target.focus({ preventScroll: true });
                }
            }
        }
        const next = opened.map((current) => wanted.find((surface) => surface.element === current.element));
        for (const surface of wanted) {
            if (!opened.some((current) => current.element === surface.element)) {
                restore.set(surface.element, document.activeElement);
                surface.element.showPopover();
                next.push(surface);
            }
        }
        opened = next;
        opened.forEach(place);
    };
}
