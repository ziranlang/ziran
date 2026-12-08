import { signal } from "ziran/ui";
import type { PointerEvent, ClickEvent } from "ziran/ui";
import { scrollBy } from "../scroll";

export interface DragPoint {
  x: number;
  y: number;
}

interface DragOptions {
  tap: (id: string) => void;
  move: (id: string, point: DragPoint) => void;
  drop: (id: string, point: DragPoint) => void;
  edge?: () => { top: number; bottom: number };
}

// One captured primary pointer. A touch scrolls until a stationary 600ms hold
// lifts it; a mouse starts dragging after six pixels. Idle views request no frames.
export function dragGesture(options: DragOptions) {
  const active = signal(""),
    moving = signal(false),
    point = signal({ x: 0, y: 0 });
  let origin = { x: 0, y: 0 },
    lastY = 0,
    touch = false,
    panning = false;
  let pressedAt = -1,
    lastFrame = -1,
    edgeAt = -1,
    carry = 0;
  function cancel() {
    active.value = "";
    moving.value = false;
    panning = false;
    edgeAt = -1;
    carry = 0;
  }
  function start(id: string, event: PointerEvent) {
    if (event.button !== 0) {
      return;
    }
    cancel();
    active.value = id;
    touch = event.pointerType === "touch";
    origin = { x: event.clientX, y: event.clientY };
    point.value = origin;
    lastY = origin.y;
    pressedAt = lastFrame = -1;
  }
  function move(event: PointerEvent) {
    if (!active.value) {
      return false;
    }
    point.value = { x: event.clientX, y: event.clientY };
    const dx = point.value.x - origin.x,
      dy = point.value.y - origin.y;
    if (!moving.value && dx * dx + dy * dy >= 36) {
      if (touch) {
        panning = true;
      } else {
        moving.value = true;
      }
    }
    if (panning) {
      scrollBy(Math.floor(lastY - point.value.y + 0.5));
    }
    lastY = point.value.y;
    if (moving.value) {
      options.move(active.value, point.value);
    }
  }
  function release(event: PointerEvent) {
    if (!active.value) {
      return;
    }
    // A release may be the first event at its final coordinates.
    move(event);
    const id = active.value,
      dragged = moving.value,
      scrolled = panning,
      at = point.value;
    cancel();
    if (dragged) {
      options.drop(id, at);
    } else if (!scrolled) {
      options.tap(id);
    }
  }
  function click(id: string, event: ClickEvent) {
    // Pointer activation is dispatched on release on every host. A browser's
    // subsequent click must not activate twice; keyboard/accessibility uses 0.
    if (event.detail === 0) {
      options.tap(id);
    }
  }
  function frame(time: number): boolean {
    if (!active.value) {
      return false;
    }
    if (pressedAt < 0) {
      pressedAt = time;
    }
    const elapsed = lastFrame < 0 ? 0 : Math.max(0, Math.min(100, time - lastFrame));
    lastFrame = time;
    let changed = false;
    if (touch && !panning && !moving.value && time - pressedAt >= 600) {
      moving.value = true;
      changed = true;
    }
    if (!moving.value) {
      return false;
    }
    if (options.edge) {
      const edge = options.edge(),
        y = point.value.y;
      const depth = Math.max(
        -2,
        Math.min(
          2,
          y < edge.top + 48
            ? (y - edge.top - 48) / 48
            : y > edge.bottom - 48
              ? (y - edge.bottom + 48) / 48
              : 0
        )
      );
      if (depth === 0) {
        edgeAt = -1;
        carry = 0;
      } else {
        if (edgeAt < 0) {
          edgeAt = time;
        }
        if (time - edgeAt >= 150) {
          carry += (700 * depth * elapsed) / 1000;
          const pixels = carry < 0 ? -Math.floor(-carry) : Math.floor(carry);
          carry -= pixels;
          if (pixels && scrollBy(pixels)) {
            changed = true;
          }
        }
      }
    }
    if (changed) {
      options.move(active.value, point.value);
    }
    return changed;
  }
  return { active, moving, point, start, move, release, cancel, click, frame };
}
