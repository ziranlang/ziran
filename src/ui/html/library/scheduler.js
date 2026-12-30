// The Prioritized Task Scheduling standard.
const PRIORITIES = ["user-blocking", "user-visible", "background"];
const signalAny = AbortSignal.any.bind(AbortSignal);
const [now, later, stopLater] = [task, setTimeout, clearTimeout];

function priorityOf(value) {
  const priority = String(value);
  if (!PRIORITIES.includes(priority)) {
    throw new TypeError(
      `The provided value '${priority}' is not a valid enum value of type TaskPriority.`
    );
  }
  return priority;
}

/** Makes SIGNAL, which the engine made, a signal with a priority. */
function prioritize(signal, state) {
  Object.setPrototypeOf(signal, TaskSignal.prototype);
  states.set(signal, { kind: "signal", self: signal, followers: [], ...state });
  return signal;
}

class TaskSignal extends AbortSignal {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  get priority() {
    return own(this, "signal").priority;
  }
  static any(signals, options) {
    const { priority = "user-visible" } = dictionary(options, "parameter 2");
    const source = states.get(priority);
    const fixed = source?.kind === "signal" ? source.priority : priorityOf(priority);
    const signal = prioritize(signalAny(signals), { priority: fixed });
    if (source) {
      source.followers.push(states.get(signal));
    }
    return signal;
  }
}

/* The engine calls the on… properties of the signals that it made. */
const listeners = new WeakMap();
Object.defineProperty(TaskSignal.prototype, "onprioritychange", {
  get() {
    return listeners.get(own(this, "signal")) ?? null;
  },
  set(value) {
    listeners.set(own(this, "signal"), typeof value === "function" ? value : null);
  },
  configurable: true
});

function changePriority(state, priority) {
  const previousPriority = state.priority;
  if (previousPriority !== priority) {
    state.priority = priority;
    for (const follower of state.followers) {
      changePriority(follower, priority);
    }
    dispatch(
      state.self,
      new TaskPriorityChangeEvent("prioritychange", { previousPriority })
    );
  }
}

class TaskController extends AbortController {
  constructor(init) {
    const { priority = "user-visible" } = dictionary(init, "parameter 1");
    const first = priorityOf(priority);
    super();
    prioritize(this.signal, { priority: first });
  }
  setPriority(value) {
    const state = own(this.signal, "signal");
    const priority = priorityOf(value);
    if (state.changing) {
      throw new DOMException("The priority is already changing.", "NotAllowedError");
    }
    state.changing = true;
    try {
      changePriority(state, priority);
    } finally {
      state.changing = false;
    }
  }
}

/** The tasks that wait, each with its priority, its number and whether it goes on. */
const waiting = [];

const rank = ({ priority, signal, goesOn }) =>
  PRIORITIES.indexOf(signal ? own(signal, "signal").priority : priority) * 2 -
  (goesOn ? 1 : 0);

function runNext() {
  if (waiting.length) {
    const next = waiting.reduce((best, item) =>
      rank(item) < rank(best) ? item : best
    );
    waiting.splice(waiting.indexOf(next), 1);
    next.run();
  }
}

function enqueue(item) {
  waiting.push(item);
  now(runNext);
}

/** Queues ACTION for the abort signal and the priority in OPTIONS. */
function schedule(action, options, goesOn) {
  const { signal, priority, delay = 0 } = options;
  if (signal !== undefined && !(signal instanceof AbortSignal)) {
    throw new TypeError("The signal is not an AbortSignal.");
  }
  const fixed = priority === undefined ? undefined : priorityOf(priority);
  const wait = Number(delay);
  if (!Number.isFinite(wait) || wait < 0) {
    throw new TypeError("The delay is outside of its range.");
  }
  return new Promise((resolve, reject) => {
    if (signal?.aborted) {
      reject(signal.reason);
      return;
    }
    const item = {
      goesOn,
      priority: fixed ?? "user-visible",
      signal:
        fixed === undefined && states.get(signal)?.kind === "signal"
          ? signal
          : undefined
    };
    let timer;
    const stop = () => {
      const at = waiting.indexOf(item);
      if (at >= 0) {
        waiting.splice(at, 1);
      }
      stopLater(timer);
      reject(signal.reason);
    };
    item.run = () => {
      signal?.removeEventListener("abort", stop);
      try {
        resolve(action());
      } catch (error) {
        reject(error);
      }
    };
    signal?.addEventListener("abort", stop);
    if (wait) {
      timer = later(() => enqueue(item), wait);
    } else {
      enqueue(item);
    }
  });
}

class Scheduler {
  constructor() {
    throw new TypeError("Illegal constructor");
  }
  postTask(callback, options) {
    return attempt(() => {
      own(this, "scheduler");
      if (typeof callback !== "function") {
        throw new TypeError("The callback is not a function.");
      }
      return schedule(() => callback(), dictionary(options, "parameter 2"), false);
    });
  }
  yield() {
    return attempt(() => {
      own(this, "scheduler");
      return schedule(() => {}, {}, true);
    });
  }
}

const scheduler = make(Scheduler, { kind: "scheduler" });

return web({
  scheduler,
  Scheduler,
  TaskController,
  TaskSignal
});
