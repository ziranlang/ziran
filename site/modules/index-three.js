let nextSurface = 0;
/** Browser image decoding, DOM events and presentation for the C Three host. */
export function threeHost(runtime, refresh) {
    const surfaces = new Map();
    const call = (name, ...args) => {
        if (!runtime.native) {
            throw Error("Three WebGL native provider is unavailable");
        }
        return runtime.native(`three.web.${name}`)(...args);
    };
    const close = (surface) => {
        surface.closed = true;
        surface.observer.disconnect();
        call("dispose", surface.native);
    };
    function create(element) {
        const canvas = document.createElement("canvas");
        canvas.id = `ziran-three-surface-${++nextSurface}`;
        element.replaceChildren(canvas);
        const surface = {
            canvas,
            native: call("create", `#${canvas.id}`),
            closed: false,
            suppressClick: false,
            pending: new Map(),
            observer: new ResizeObserver(refresh)
        };
        surface.observer.observe(element);
        for (const name of [
            "click",
            "contextmenu",
            "pointerdown",
            "pointermove",
            "pointerup",
            "pointercancel",
            "pointerleave",
            "wheel"
        ]) {
            canvas.addEventListener(name, (event) => {
                if (name === "click" && surface.suppressClick) {
                    surface.suppressClick = false;
                    event.preventDefault();
                    event.stopPropagation();
                    return;
                }
                const pointer = event;
                if (name.startsWith("pointer") && !pointer.isPrimary) {
                    return;
                }
                if ((name === "pointerdown" || name === "pointerup") &&
                    pointer.button !== 0) {
                    return;
                }
                const bounds = canvas.getBoundingClientRect();
                const x = Math.floor(((pointer.clientX - bounds.left) * canvas.width) / bounds.width);
                const y = Math.floor(((pointer.clientY - bounds.top) * canvas.height) / bounds.height);
                const names = {
                    click: "onClick",
                    contextmenu: "onContextMenu",
                    pointerdown: "onPointerDown",
                    pointermove: "onPointerMove",
                    pointerup: "onPointerUp",
                    pointercancel: "onPointerCancel",
                    pointerleave: "onPointerLeave",
                    wheel: "onWheel"
                };
                const wheel = event;
                const payload = {
                    clientX: pointer.clientX,
                    clientY: pointer.clientY,
                    button: pointer.button,
                    detail: pointer.detail,
                    shiftKey: pointer.shiftKey,
                    ctrlKey: pointer.ctrlKey,
                    altKey: pointer.altKey,
                    pointerType: pointer.pointerType || "mouse",
                    pixels: name === "wheel"
                        ? wheel.deltaY *
                            (wheel.deltaMode === 1
                                ? 16
                                : wheel.deltaMode === 2
                                    ? window.innerHeight
                                    : 1)
                        : undefined
                };
                const result = call("event", surface.native, names[name], x, y, payload);
                if (name === "pointerdown") {
                    surface.suppressClick = Boolean(result & 4);
                    if (result & 4) {
                        canvas.setPointerCapture(pointer.pointerId);
                    }
                }
                if (result & 2) {
                    event.preventDefault();
                    event.stopPropagation();
                }
                if (result & 1) {
                    refresh();
                }
            }, { passive: false });
        }
        return surface;
    }
    function bytes(pixels) {
        const chunks = [];
        for (let start = 0; start < pixels.length; start += 16384) {
            chunks.push(String.fromCharCode(...pixels.slice(start, start + 16384)));
        }
        return chunks.join("");
    }
    async function texture(surface, id) {
        let bitmap;
        let owned = false;
        if (id < 0) {
            const image = runtime.image?.(-id);
            if (!image) {
                throw Error(`Three image handle ${-id} is unavailable`);
            }
            bitmap = image;
        }
        else {
            const resource = runtime.program.resources?.[id];
            if (!resource ||
                !["image/png", "image/webp", "image/avif"].includes(resource.mime)) {
                throw Error(`Three texture resource ${id} is unavailable or unsupported`);
            }
            if (resource.mime === "image/png") {
                call("png", surface.native, id, bytes(resource.bytes));
                return;
            }
            bitmap = await createImageBitmap(new Blob([Uint8Array.from(resource.bytes)], { type: resource.mime }), {
                premultiplyAlpha: "none",
                colorSpaceConversion: "none"
            });
            owned = true;
        }
        try {
            if (surface.closed) {
                return;
            }
            if (!bitmap.width ||
                !bitmap.height ||
                bitmap.width > 16384 ||
                bitmap.height > 16384 ||
                bitmap.width * bitmap.height > 16777216) {
                throw Error("invalid Three texture dimensions");
            }
            const canvas = new OffscreenCanvas(bitmap.width, bitmap.height);
            const context = canvas.getContext("2d", { willReadFrequently: true });
            if (!context) {
                throw Error("Three texture pixel decoding is unavailable");
            }
            context.drawImage(bitmap, 0, 0);
            const pixels = context.getImageData(0, 0, bitmap.width, bitmap.height).data;
            call("texture", surface.native, id, bitmap.width, bitmap.height, bytes(pixels));
        }
        finally {
            if (owned) {
                bitmap.close();
            }
        }
    }
    return {
        update(scenes) {
            const wanted = new Set(scenes.map(({ element }) => element));
            for (const [element, surface] of surfaces) {
                if (!wanted.has(element)) {
                    close(surface);
                    surfaces.delete(element);
                }
            }
            for (const { element, value } of scenes) {
                const bounds = element.getBoundingClientRect();
                const width = Math.round(bounds.width), height = Math.round(bounds.height);
                if (width <= 0 || height <= 0) {
                    continue;
                }
                let surface = surfaces.get(element);
                if (!surface) {
                    surface = create(element);
                    surfaces.set(element, surface);
                }
                const missing = call("update", surface.native, value, width, height);
                if (!missing.length) {
                    call("draw", surface.native);
                    continue;
                }
                for (const id of missing) {
                    if (surface.pending.has(id)) {
                        continue;
                    }
                    const current = surface;
                    const pending = texture(current, id).then(() => {
                        current.pending.delete(id);
                        if (!current.closed) {
                            refresh();
                        }
                    });
                    current.pending.set(id, pending);
                }
            }
        },
        dispose() {
            for (const surface of surfaces.values()) {
                close(surface);
            }
            surfaces.clear();
        }
    };
}
