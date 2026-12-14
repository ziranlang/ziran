export interface FrameBinding {
  element: Element;
  transitionTypes?: string[];
  background?: boolean;
  paint?: (source: unknown) => void;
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
export function frameHost(refresh: (types?: string[]) => void, signal: AbortSignal) {
  let bindings: FrameBinding[] = [];
  let request: { id: number; background: boolean } | undefined;
  let serving = false;
  let lastTick = -Infinity;
  let observer: ResizeObserver | undefined;
  const rendered = (binding: FrameBinding) =>
    (!document.hidden || serving || binding.background) &&
    binding.element.isConnected &&
    binding.element.getClientRects().length > 0;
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
    // Snapshot visibility before invoking handlers, which may change the view.
    const visible =
      bindings.length === 1 && rendered(bindings[0])
        ? bindings
        : bindings.filter(rendered);
    let types: Set<string> | undefined;
    for (const { handler, transitionTypes, paint, element } of visible) {
      if (signal.aborted) {
        return;
      }
      const result = invokeHandler(handler, time);
      if (Number.isFinite(result?.offsetX) && Number.isFinite(result?.offsetY) &&
          element instanceof HTMLElement && Math.abs(result.offsetX) <= 32767 &&
          Math.abs(result.offsetY) <= 32767) {
        if (!changed) {
          const translate = `${result.offsetX}px ${result.offsetY}px`;
          if (element.style.translate !== translate) element.style.translate = translate;
          if (paint && result.source) paint(result.source);
        }
        continue;
      }
      // A live image handle changes only this surface. Leave the view tree and
      // all unrelated controls untouched until a handler requests a refresh.
      if (paint && Number.isInteger(result?.__ziranImage) && result.__ziranImage > 0) {
        if (!changed) {
          paint(result);
        }
        continue;
      }
      if (result !== false) {
        changed = true;
        if (transitionTypes) {
          types ??= new Set();
          for (const type of transitionTypes) {
            types.add(type);
          }
        }
      }
    }
    if (changed) {
      refresh(types && [...types]);
    } else {
      schedule();
    }
  };
  const schedule = () => {
    if (signal.aborted) {
      return;
    }
    const background = document.hidden;
    const pending = bindings.some(rendered);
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
  document.addEventListener("visibilitychange", schedule, { signal });
  signal.addEventListener("abort", () => {
    cancel();
    observer?.disconnect();
    bindings = [];
  });
  const update = (wanted: FrameBinding[]) => {
    if (!bindings.length && !wanted.length) {
      return;
    }
    if (
      bindings.length !== wanted.length ||
      wanted.some((item, i) => item.element !== bindings[i].element)
    ) {
      observer?.disconnect();
      for (const { element } of wanted) {
        observer ??= new ResizeObserver(schedule);
        observer.observe(element);
      }
    }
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
