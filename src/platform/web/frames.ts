export interface FrameBinding {
  element: Element;
  handler: Function & { arity?: number; builtin?: number };
}

export function invokeHandler(handler: FrameBinding["handler"], payload: unknown) {
  return handler.builtin !== undefined && handler.arity === 0
    ? handler()
    : handler(payload);
}

const SERVICE_INTERVAL_MS = 250;

// Static views request no frames. A mounted service also needs time to finish
// app work while a different tab is visible.
export function frameHost(refresh: () => void) {
  let bindings: FrameBinding[] = [];
  let request: { id: number; background: boolean } | undefined;
  let serving = false;
  let lastTick = -Infinity;
  let observed = new Set<Element>();
  const rendered = (binding: FrameBinding) =>
    binding.element.isConnected && binding.element.getClientRects().length > 0;
  const cancel = () => {
    if (request) {
      if (request.background) {
        clearTimeout(request.id);
      } else {
        cancelAnimationFrame(request.id);
      }
      request = undefined;
    }
  };
  const tick = (time: number) => {
    request = undefined;
    lastTick = time;
    let changed = false;
    for (const { handler } of bindings.filter(rendered)) {
      if (invokeHandler(handler, time) !== false) {
        changed = true;
      }
    }
    if (changed) {
      refresh();
    } else {
      schedule();
    }
  };
  const schedule = () => {
    const background = document.hidden;
    const pending = (!background || serving) && bindings.some(rendered);
    if (request && (!pending || request.background !== background)) {
      cancel();
    }
    if (!pending || request) {
      return;
    }
    const id = background
      ? window.setTimeout(() => tick(performance.now()), SERVICE_INTERVAL_MS)
      : requestAnimationFrame(tick);
    request = { id, background };
  };
  // CSS can reveal an element without an application event (for example hover).
  // Observe layout changes rather than polling hidden callbacks every frame.
  const observer = new ResizeObserver(schedule);
  document.addEventListener("visibilitychange", schedule);
  const update = (wanted: FrameBinding[]) => {
    const next = new Set(wanted.map((binding) => binding.element));
    for (const element of observed) {
      if (!next.has(element)) {
        observer.unobserve(element);
      }
    }
    for (const element of next) {
      if (!observed.has(element)) {
        observer.observe(element);
      }
    }
    observed = next;
    bindings = wanted;
    schedule();
  };
  return {
    update,
    setServing(active: boolean) {
      serving = active;
      schedule();
    },
    advanceServiceFrames() {
      // Requests can reach a background tab even when its timers are throttled.
      const time = performance.now();
      if (document.hidden && serving && time - lastTick >= SERVICE_INTERVAL_MS) {
        cancel();
        tick(time);
      }
    }
  };
}
