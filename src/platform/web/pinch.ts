// Host plumbing only: all recognition, identities, focal and scale math live in C99.
export function pinchHost(
  element: Element,
  runtime: any,
  handler: () => Function,
  pointer: (name: string, event: any) => void,
  refresh: () => void,
  ownerSignal: AbortSignal
) {
  const controller = new AbortController();
  const signal = controller.signal;
  if (!runtime.pinch) {
    throw Error("onPinch requires the portable C gesture host");
  }
  const recognizer = runtime.pinch();
  const points = new Map<number, [number, number]>();
  let activeHandler: Function | undefined;
  let disposed = false;
  let pinching = false,
    suppressClick = false,
    primary: number | undefined;
  const packet = (e: PointerEvent) => ({
    clientX: e.clientX,
    clientY: e.clientY,
    button: 0,
    detail: 0,
    shiftKey: e.shiftKey,
    ctrlKey: e.ctrlKey,
    altKey: e.altKey,
    pointerType: "touch"
  });
  const receive = (phase: number) => (event: Event) => {
    const e = event as PointerEvent;
    if (e.pointerType !== "touch") {
      return;
    }
    if (phase === 0) {
      if (points.size >= 32) {
        return;
      }
      if (!points.size) {
        primary = e.pointerId;
        suppressClick = false;
      }
      points.set(e.pointerId, [e.clientX, e.clientY]);
      element.setPointerCapture(e.pointerId);
    } else if (!points.has(e.pointerId)) {
      return;
    }
    points.set(e.pointerId, [e.clientX, e.clientY]);
    // A lone pan needs no snapshot allocation or Wasm crossing.
    let gesture;
    if (points.size > 1 || pinching) {
      const ids = [...points.keys()];
      const samples = ids.flatMap((id) => [id, ...points.get(id)!]);
      gesture = recognizer.update(samples, ids.indexOf(e.pointerId), phase);
    }
    if (gesture?.phase === "start") {
      pointer("onPointerCancel", packet(e));
      pinching = true;
      suppressClick = true;
    }
    if (gesture) {
      activeHandler = handler();
    }
    const handled = gesture ? activeHandler!(gesture) : false;
    if (phase >= 2) {
      points.delete(e.pointerId);
      if (phase === 3) {
        points.clear();
      }
    }
    if (gesture?.phase === "end" || gesture?.phase === "cancel") {
      pinching = false;
      const next = points.entries().next().value;
      primary = next?.[0];
      if (next) {
        pointer("onPointerDown", {
          ...packet(e),
          clientX: next[1][0],
          clientY: next[1][1]
        });
      }
    } else if (!gesture && !pinching && e.pointerId === primary) {
      pointer(
        ["onPointerDown", "onPointerMove", "onPointerUp", "onPointerCancel"][phase],
        packet(e)
      );
    }
    e.preventDefault();
    e.stopImmediatePropagation();
    if (gesture && handled !== false) {
      refresh();
    }
  };
  for (const [phase, name] of [
    "pointerdown",
    "pointermove",
    "pointerup",
    "pointercancel"
  ].entries()) {
    element.addEventListener(name, receive(phase), {
      capture: true,
      passive: false,
      signal
    });
  }
  element.addEventListener(
    "click",
    (e) => {
      if (suppressClick && (e as MouseEvent).detail > 0) {
        e.preventDefault();
        e.stopImmediatePropagation();
      }
    },
    { capture: true, signal }
  );
  element.addEventListener(
    "lostpointercapture",
    (e) => {
      const pointerEvent = e as PointerEvent;
      if (points.has(pointerEvent.pointerId)) {
        receive(3)(pointerEvent);
      }
    },
    { signal }
  );
  window.addEventListener(
    "blur",
    () => {
      const first = points.entries().next().value;
      if (first) {
        receive(3)(
          new PointerEvent("pointercancel", {
            pointerType: "touch",
            pointerId: first[0],
            clientX: first[1][0],
            clientY: first[1][1]
          })
        );
      }
    },
    { signal }
  );
  const dispose = () => {
    if (disposed) {
      return;
    }
    disposed = true;
    controller.abort();
    // The DOM handler table may already have been removed. Finish the old
    // interaction with its retained callback, without requesting a new render.
    try {
      if (pinching && points.size && activeHandler) {
        const ids = [...points.keys()];
        const cancel = recognizer.update(
          ids.flatMap((id) => [id, ...points.get(id)!]),
          0,
          3
        );
        pinching = false;
        if (cancel) {
          activeHandler(cancel);
        }
      }
    } finally {
      points.clear();
      recognizer.dispose();
      ownerSignal.removeEventListener("abort", dispose);
    }
  };
  ownerSignal.addEventListener("abort", dispose, { once: true });
  return dispose;
}
