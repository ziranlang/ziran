import { wait, type Case } from "./case.ts";
import { exerciseEvent, eventMethods } from "./synthetic.ts";

// An outer and an inner view each hold a PanResponder of their own. A mode says which
// callbacks claim the contact and which phases the host sends to the inner view.
type Mode = {
  name: string;
  tag: number;
  phases: string[];
  claims: Record<string, boolean>;
  needs: string[];
};
const modes: Omit<Mode, "tag">[] = [
  {
    name: "release",
    phases: ["start", "move", "move", "end"],
    claims: { "inner StartShouldSet": true, "inner ShouldBlockNativeResponder": false },
    needs: ["inner Grant", "inner Start", "inner Move", "inner End", "inner Release"]
  },
  {
    name: "cancel",
    phases: ["start", "move", "move", "cancel"],
    claims: { "inner MoveShouldSet": true },
    needs: ["inner Grant", "inner Move", "inner End", "inner Terminate"]
  },
  {
    name: "capture at start",
    phases: ["start", "end"],
    claims: { "outer StartShouldSetCapture": true, "inner StartShouldSet": true },
    needs: ["outer Grant", "outer Release"]
  },
  {
    name: "capture on move",
    phases: ["start", "move", "move", "end"],
    claims: { "outer MoveShouldSetCapture": true },
    needs: ["outer Grant", "outer Move", "outer Release"]
  },
  {
    name: "refused",
    phases: ["start", "move", "end"],
    claims: {
      "inner StartShouldSet": true,
      "outer MoveShouldSet": true,
      "inner TerminationRequest": false
    },
    needs: ["outer Reject", "inner Release"]
  },
  {
    name: "handed over",
    phases: ["start", "move", "move", "end"],
    claims: {
      "inner StartShouldSet": true,
      "outer MoveShouldSet": true,
      "inner TerminationRequest": true
    },
    needs: ["inner Terminate", "outer Move", "outer Release"]
  }
];
export const pans: Mode[] = modes.map((mode, i) => ({ ...mode, tag: 19001 + i * 10 }));

const asks = [
  "StartShouldSet",
  "StartShouldSetCapture",
  "MoveShouldSet",
  "MoveShouldSetCapture"
];
const passive = [
  "Grant",
  "Reject",
  "Start",
  "Move",
  "End",
  "Release",
  "Terminate",
  "TerminationRequest"
];
const callback = (name: string) =>
  name === "ShouldBlockNativeResponder"
    ? "onShouldBlockNativeResponder"
    : !asks.includes(name)
      ? `onPanResponder${name}`
      : name.endsWith("Capture")
        ? `on${name.slice(0, -7)}PanResponderCapture`
        : `on${name}PanResponder`;
const callbacks = [...asks, ...passive, "ShouldBlockNativeResponder"];

// The clock decides the times and the speed. Keep what does not depend on it.
const history = (h: any) => [
  h.numberActiveTouches,
  h.indexOfSingleActiveTouch,
  Number.isFinite(h.mostRecentTimeStamp),
  h.touchBank.map((t: any) => [
    t.touchActive,
    t.startPageX,
    t.startPageY,
    t.previousPageX,
    t.previousPageY,
    t.currentPageX,
    t.currentPageY,
    t.startTimeStamp <= t.previousTimeStamp,
    t.previousTimeStamp <= t.currentTimeStamp,
    t.currentTimeStamp === h.mostRecentTimeStamp
  ])
];

export type PanLog = { calls: any[]; events: any[]; histories: any[]; ids: any[] };
export const panLog = (): PanLog => ({ calls: [], events: [], histories: [], ids: [] });

export function panTree(R: any, create: any, mode: Mode, log: PanLog) {
  const claims: any = mode.claims;
  const handlers = (role: string) => {
    const config: any = {};
    for (const name of callbacks) {
      config[callback(name)] = (event: any, gesture: any) => {
        const key = `${role} ${name}`;
        log.calls.push([
          key,
          gesture.x0,
          gesture.y0,
          gesture.moveX,
          gesture.moveY,
          gesture.dx,
          gesture.dy,
          Math.sign(gesture.vx),
          Math.sign(gesture.vy),
          gesture.numberActiveTouches
        ]);
        log.ids.push([role, gesture.stateID]);
        log.histories.push([key, history(event.touchHistory)]);
        // Stopping an event here must not reach the next callback's event.
        log.events.push([key, event.nativeEvent.pageX, exerciseEvent(event)]);
        return claims[key] ?? false;
      };
    }
    return R.PanResponder.create(config).panHandlers;
  };
  const [outer, inner] = [handlers("outer"), handlers("inner")];
  return create(
    R.View,
    { nativeID: `outer-${mode.tag}`, ...outer },
    create(R.View, { nativeID: `inner-${mode.tag}`, ...inner })
  );
}

const gestures = [
  "x0",
  "y0",
  "moveX",
  "moveY",
  "dx",
  "dy",
  "vx",
  "vy",
  "numberActiveTouches"
];

// The callbacks that each mode is there to show.
const shown: Record<string, string[]> = {
  release: [
    "Start",
    "Grant",
    "Move",
    "End",
    "Release",
    "StartShouldSet",
    "ShouldBlockNativeResponder"
  ],
  cancel: ["Terminate", "MoveShouldSet"],
  "capture at start": ["StartShouldSetCapture"],
  "capture on move": ["MoveShouldSetCapture"],
  refused: ["Reject", "TerminationRequest"],
  "handed over": ["TerminationRequest", "Terminate"]
};

/** SEND delivers one phase of a contact to the inner view. */
export function panCases(
  open: (mode: Mode) => {
    log: PanLog;
    send: (phase: string, i: number) => any;
    close: () => any;
  }
): Case[] {
  return pans.flatMap((mode) => {
    let result: PanLog;
    const played = async () => {
      if (!result) {
        const { log, send, close } = open(mode);
        try {
          for (const [i, phase] of mode.phases.entries()) {
            send(phase, i);
            // Speed needs time between two movements.
            await wait(4);
          }
        } finally {
          close();
        }
        for (const need of mode.needs) {
          if (!log.calls.some(([key]) => key === need)) {
            throw Error(`Missing ${need}: ${JSON.stringify(log.calls)}`);
          }
        }
        result = log;
      }
      return result;
    };
    const called = shown[mode.name];
    return [
      {
        id: `PanResponder ${mode.name}: callbacks and gesture`,
        covers: [
          ...called.map((name) => `PanResponderCallbacks.${callback(name)}`),
          ...(mode.name === "release"
            ? gestures.map((name) => `PanResponderGestureState.${name}`)
            : [])
        ],
        run: async () => (await played()).calls
      },
      {
        id: `PanResponder ${mode.name}: touch history`,
        covers: [
          "ResponderSyntheticEvent.touchHistory",
          "GestureResponderEvent.touchHistory"
        ],
        run: async () => (await played()).histories
      },
      {
        id: `PanResponder ${mode.name}: events`,
        covers: [
          ...eventMethods("ResponderSyntheticEvent"),
          "ResponderSyntheticEvent.nativeEvent"
        ],
        run: async () => (await played()).events
      },
      {
        // Each responder keeps one number for life, unlike that of any other.
        id: `PanResponder ${mode.name}: identity`,
        covers: ["PanResponderGestureState.stateID"],
        run: async () => {
          const { ids } = await played();
          const of = (role: string) => [
            ...new Set(ids.filter((row) => row[0] === role).map((row) => row[1]))
          ];
          const [outer, inner] = [of("outer"), of("inner")];
          return [outer.length, inner.length, typeof inner[0], outer[0] !== inner[0]];
        }
      }
    ];
  });
}
