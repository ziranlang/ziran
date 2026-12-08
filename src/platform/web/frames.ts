export interface FrameBinding {
  element: Element;
  handler: Function & { arity?: number };
}

// Scheduling lives in the optional UI host. Static views request no frames.
export function frameHost(refresh: () => void) {
  let bindings: FrameBinding[] = [],
    request: number | undefined;
  let observed = new Set<Element>();
  const rendered = (binding: FrameBinding) =>
    binding.element.isConnected && binding.element.getClientRects().length > 0;
  const schedule = () => {
    const pending = bindings.some(rendered);
    if (!pending && request !== undefined) {
      cancelAnimationFrame(request);
      request = undefined;
    }
    if (!pending || request !== undefined) {
      return;
    }
    request = requestAnimationFrame((time) => {
      request = undefined;
      const snapshot = bindings.filter(rendered);
      let changed = false;
      for (const { handler } of snapshot) {
        if (handler(...(handler.arity === 0 ? [] : [time])) !== false) {
          changed = true;
        }
      }
      if (changed) {
        refresh();
      } else {
        schedule();
      }
    });
  };
  // CSS can reveal an element without an application event (for example hover).
  // Observe layout changes rather than polling hidden callbacks every frame.
  const observer = new ResizeObserver(schedule);
  return (wanted: FrameBinding[]) => {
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
}
