// Integer-pixel scrolling policy, independent of a UI host or clock service.
export interface ScrollMotion {
  offset: number;
  target: number;
  velocity: number;
  phase: "idle" | "glide" | "drag" | "release" | "fling";
  sampledAt: number;
  sampledOffset: number;
}

export function scrollMotion(): ScrollMotion {
  return {
    offset: 0,
    target: 0,
    velocity: 0,
    phase: "idle",
    sampledAt: -1,
    sampledOffset: 0
  };
}

function clamp(offset: number, maximum: number): number {
  return Math.max(0, Math.min(Math.max(0, Math.floor(maximum)), Math.floor(offset)));
}

export function scrollTo(state: ScrollMotion, offset: number, maximum: number) {
  state.offset = clamp(offset, maximum);
  state.target = state.offset;
  state.velocity = 0;
  state.phase = "idle";
  state.sampledAt = -1;
  state.sampledOffset = state.offset;
}

function glide(state: ScrollMotion, elapsed: number) {
  const distance = state.target - state.offset,
    share = Math.min(1, (elapsed * 18) / 1000);
  if (distance !== 0 && elapsed > 0) {
    const pixels = Math.max(1, Math.floor(Math.abs(distance) * share));
    state.offset += distance < 0 ? -pixels : pixels;
  }
  if (state.offset === state.target) {
    state.phase = "idle";
  }
}

export function scrollGlide(state: ScrollMotion, delta: number, maximum: number) {
  const active = state.phase === "glide";
  state.target = clamp((active ? state.target : state.offset) + delta, maximum);
  state.velocity = 0;
  state.phase = "glide";
  if (!active) {
    state.sampledAt = -1;
    glide(state, 16);
  }
}

export function scrollBegin(state: ScrollMotion, maximum: number) {
  scrollTo(state, state.offset, maximum);
  state.phase = "drag";
}

export function scrollDrag(state: ScrollMotion, offset: number, maximum: number) {
  state.offset = clamp(offset, maximum);
}

export function scrollRelease(state: ScrollMotion) {
  state.phase = "release";
}

// Call only while phase is active. Return true when pixels or scheduling change.
export function scrollFrame(
  state: ScrollMotion,
  time: number,
  maximum: number
): boolean {
  const before = state.offset,
    phase = state.phase;
  state.offset = clamp(state.offset, maximum);
  state.target = clamp(state.target, maximum);
  const gap = state.sampledAt < 0 ? 0 : Math.max(0, time - state.sampledAt),
    elapsed = Math.min(100, gap);
  if (phase === "drag" || phase === "release") {
    const moved = state.offset - state.sampledOffset;
    if (elapsed > 0 && (phase === "drag" || moved !== 0)) {
      state.velocity = ((moved * 1000) / elapsed) * 0.7 + state.velocity * 0.3;
    }
    if (phase === "release") {
      state.phase =
        gap > 0 && gap < 100 && Math.abs(state.velocity) >= 150 ? "fling" : "idle";
      if (state.phase === "idle") {
        state.velocity = 0;
      }
    }
  } else if (phase === "glide") {
    glide(state, elapsed);
  } else if (phase === "fling" && elapsed > 0) {
    const pixels = Math.floor((Math.abs(state.velocity) * elapsed) / 1000);
    const next = state.offset + (state.velocity < 0 ? -pixels : pixels);
    state.offset = clamp(next, maximum);
    state.velocity *= Math.max(0, 1 - (3.5 * elapsed) / 1000);
    if (next <= 0 || next >= maximum || Math.abs(state.velocity) < 20) {
      state.phase = "idle";
      state.velocity = 0;
    }
  }
  state.sampledAt = time;
  state.sampledOffset = state.offset;
  return state.offset !== before || state.phase !== phase;
}
