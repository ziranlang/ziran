import { fails, wait, type Case } from "./case.ts";

// Every case runs unchanged on React Native. R holds the public API of either side.
export const animated = (R: any): Case[] => [
  {
    id: "Animated.Value",
    covers: ["Animated.Value"],
    run: () => {
      const v: any = new R.Animated.Value(3);
      const seen: any[] = [];
      const id: any = v.addListener((e: any) => seen.push(e.value));
      v.setValue(5);
      v.setOffset(2);
      v.setValue(6);
      v.flattenOffset();
      v.removeListener(id);
      v.setValue(1);
      return [seen, v.__getValue()];
    }
  },
  {
    id: "Animated.Interpolation",
    covers: ["Animated.Interpolation"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      const i: any = v.interpolate({
        inputRange: [0, 0.5, 1],
        outputRange: ["0deg", "90deg", "100deg"],
        extrapolateLeft: "clamp"
      });
      return [-1, 0, 0.25, 0.5, 1, 2].map((x: any) => {
        v.setValue(x);
        return i.__getValue();
      });
    }
  },
  {
    id: "Animated.ValueXY",
    covers: ["Animated.ValueXY"],
    run: () => {
      const v: any = new R.Animated.ValueXY({ x: 1, y: 2 });
      v.setValue({ x: 4, y: 5 });
      v.setOffset({ x: 1, y: 1 });
      const l: any = v.getLayout(),
        t: any = v.getTranslateTransform();
      return [
        v.__getValue(),
        l.left.__getValue(),
        l.top.__getValue(),
        t[0].translateX.__getValue(),
        t[1].translateY.__getValue()
      ];
    }
  },
  {
    id: "Animated.Color",
    covers: ["Animated.Color"],
    run: () => {
      const v: any = new R.Animated.Color("rgba(1,2,3,0.5)");
      return [
        v.r.__getValue(),
        v.g.__getValue(),
        v.b.__getValue(),
        v.a.__getValue(),
        v.__getValue()
      ];
    }
  },
  {
    id: "Animated.add",
    covers: ["Animated.add"],
    run: () => {
      const a: any = new R.Animated.Value(7),
        b: any = new R.Animated.Value(2);
      const n: any = R.Animated.add(a, b);
      const f: any = n.__getValue();
      a.setValue(9);
      return [f, n.__getValue()];
    }
  },
  {
    id: "Animated.subtract",
    covers: ["Animated.subtract"],
    run: () => {
      const a: any = new R.Animated.Value(7),
        b: any = new R.Animated.Value(2);
      const n: any = R.Animated.subtract(a, b);
      const f: any = n.__getValue();
      a.setValue(9);
      return [f, n.__getValue()];
    }
  },
  {
    id: "Animated.divide",
    covers: ["Animated.divide"],
    run: () => {
      const a: any = new R.Animated.Value(7),
        b: any = new R.Animated.Value(2);
      const n: any = R.Animated.divide(a, b);
      const f: any = n.__getValue();
      a.setValue(9);
      return [f, n.__getValue()];
    }
  },
  {
    id: "Animated.multiply",
    covers: ["Animated.multiply"],
    run: () => {
      const a: any = new R.Animated.Value(7),
        b: any = new R.Animated.Value(2);
      const n: any = R.Animated.multiply(a, b);
      const f: any = n.__getValue();
      a.setValue(9);
      return [f, n.__getValue()];
    }
  },
  {
    id: "Animated.modulo",
    covers: ["Animated.modulo"],
    run: () => {
      const a: any = new R.Animated.Value(-7);
      return R.Animated.modulo(a, 3).__getValue();
    }
  },
  {
    id: "Animated.diffClamp",
    covers: ["Animated.diffClamp"],
    run: () => {
      const a: any = new R.Animated.Value(0);
      const n: any = R.Animated.diffClamp(a, 0, 20);
      return [10, 30, 25, -40, 5].map((x: any) => {
        a.setValue(x);
        return n.__getValue();
      });
    }
  },
  {
    id: "Animated.event",
    covers: ["Animated.event"],
    run: () => {
      const x: any = new R.Animated.Value(0);
      const got: any[] = [];
      const h: any = R.Animated.event([{ nativeEvent: { contentOffset: { x } } }], {
        useNativeDriver: false,
        listener: (e: any) => got.push(e.nativeEvent.contentOffset.x)
      });
      h({ nativeEvent: { contentOffset: { x: 42 } } });
      return [x.__getValue(), got];
    }
  },
  {
    id: "Animated.sequence",
    covers: ["Animated.sequence"],
    run: () => {
      const log: any[] = [];
      const mk = (n: any) => ({
        start(cb: any) {
          log.push(n);
          cb && cb({ finished: true });
        },
        stop() {
          log.push("stop" + n);
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const a: any = R.Animated.sequence([mk(1), mk(2), mk(3)]);
      a.start((r: any) => log.push(r.finished));
      a.reset();
      return log;
    }
  },
  {
    id: "Animated.parallel",
    covers: ["Animated.parallel"],
    run: () => {
      const log: any[] = [];
      const mk = (n: any) => ({
        start(cb: any) {
          log.push(n);
          cb && cb({ finished: true });
        },
        stop() {
          log.push("stop" + n);
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const a: any = R.Animated.parallel([mk(1), mk(2), mk(3)]);
      a.start((r: any) => log.push(r.finished));
      a.reset();
      return log;
    }
  },
  {
    id: "Animated.Value.offset",
    covers: ["Animated.Value"],
    run: () => {
      const v: any = new R.Animated.Value(3);
      v.setOffset(10);
      v.setValue(4);
      v.extractOffset();
      const a: any = v.__getValue();
      v.setValue(1);
      const b: any = v.__getValue();
      v.resetAnimation();
      return [a, b, v.__getValue()];
    }
  },
  {
    id: "Animated.Value.listeners",
    covers: ["Animated.Value"],
    run: () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [];
      const a: any = v.addListener((e: any) => log.push(["a", e.value]));
      v.addListener((e: any) => log.push(["b", e.value]));
      v.setValue(1);
      v.removeListener(a);
      v.setValue(2);
      log.push(v.hasListeners());
      v.removeAllListeners();
      v.setValue(3);
      log.push(v.hasListeners());
      return log;
    }
  },
  {
    id: "Animated.Value.stop",
    covers: ["Animated.Value"],
    run: () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [];
      R.Animated.timing(v, {
        toValue: 1,
        duration: 5000,
        useNativeDriver: false
      }).start((r: any) => log.push(r.finished));
      v.stopAnimation((x: any) => log.push(typeof x));
      return log;
    }
  },
  {
    id: "Animated.ValueXY.listen",
    covers: ["Animated.ValueXY"],
    run: () => {
      const v: any = new R.Animated.ValueXY({ x: 1, y: 2 }),
        log: any[] = [];
      const id: any = v.addListener((e: any) => log.push([e.x, e.y]));
      v.setValue({ x: 4, y: 5 });
      v.x.setValue(9);
      v.removeListener(id);
      v.setValue({ x: 0, y: 0 });
      v.resetAnimation((e: any) => log.push([e.x, e.y]));
      return log;
    }
  },
  {
    id: "Animated.Interpolation.color",
    covers: ["Animated.Interpolation"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      const i: any = v.interpolate({
        inputRange: [0, 1],
        outputRange: ["red", "#0000ff80"]
      });
      return [-1, 0, 0.25, 0.5, 1, 2].map((x: any) => {
        v.setValue(x);
        return i.__getValue();
      });
    }
  },
  {
    id: "Animated.Interpolation.modes",
    covers: ["Animated.Interpolation"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      const out: any[] = [];
      for (const o of [
        { extrapolate: "clamp" },
        { extrapolate: "identity" },
        { extrapolateLeft: "clamp", extrapolateRight: "extend" },
        { easing: R.Easing.quad }
      ] as any) {
        const i: any = v.interpolate({
          inputRange: [0, 1, 3],
          outputRange: [10, 20, 0],
          ...o
        });
        out.push(
          [-1, 0.5, 1, 2, 4].map((x: any) => {
            v.setValue(x);
            return i.__getValue();
          })
        );
      }
      return out;
    }
  },
  {
    id: "Animated.Interpolation.errors",
    covers: ["Animated.Interpolation"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      return [
        { inputRange: [1, 0], outputRange: [0, 1] },
        { inputRange: [0, 1], outputRange: [0] },
        { inputRange: [0, 1, 2], outputRange: [0, 1] },
        { inputRange: [0, 1], outputRange: ["1px", "1em"] },
        { inputRange: [0, 1], outputRange: ["a", "b"] }
      ].map((c: any) => fails(() => v.interpolate(c)));
    }
  },
  {
    id: "Animated.Interpolation.infinite",
    covers: ["Animated.Interpolation"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      const i: any = v.interpolate({
        inputRange: [-Infinity, 0],
        outputRange: [-Infinity, 0]
      });
      return [-1, 0, 0.25, 0.5, 1, 2].map((x: any) => {
        v.setValue(x);
        return i.__getValue();
      });
    }
  },
  {
    id: "Animated.chain",
    covers: ["Animated.add", "Animated.multiply", "Animated.Interpolation"],
    run: () => {
      const a: any = new R.Animated.Value(1);
      const n: any = R.Animated.multiply(R.Animated.add(a, 2), 10).interpolate({
        inputRange: [0, 100],
        outputRange: ["0 1", "10 .5"]
      });
      const f: any = n.__getValue();
      a.setValue(8);
      return [f, n.__getValue()];
    }
  },
  {
    id: "Animated.timing",
    covers: ["Animated.timing"],
    run: async () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [],
        seen: any[] = [];
      v.addListener((e: any) => seen.push(e.value));
      await new Promise((done: any) =>
        R.Animated.timing(v, {
          useNativeDriver: false,
          toValue: 10,
          duration: 300
        }).start((r: any) => {
          log.push(r.finished);
          done();
        })
      );
      return [
        log,
        seen[seen.length - 1],
        seen.length > 2,
        seen.every((x: any, i: any) => !i || x >= seen[i - 1])
      ];
    }
  },
  {
    id: "Animated.timing.easing",
    covers: ["Animated.timing"],
    run: async () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [],
        seen: any[] = [];
      v.addListener((e: any) => seen.push(e.value));
      await new Promise((done: any) =>
        R.Animated.timing(v, {
          useNativeDriver: false,
          toValue: 10,
          duration: 0,
          easing: R.Easing.linear
        }).start((r: any) => {
          log.push(r.finished);
          done();
        })
      );
      return [log, seen];
    }
  },
  {
    id: "Animated.spring",
    covers: ["Animated.spring"],
    run: async () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [],
        seen: any[] = [];
      // The first listener notification can be one or more milliseconds into
      // the animation. Read the start synchronously and check the trajectory.
      const initial = v.__getValue();
      v.addListener((e: any) => seen.push(e.value));
      await new Promise((done: any) =>
        R.Animated.spring(v, {
          useNativeDriver: false,
          toValue: 1,
          stiffness: 4000,
          damping: 40,
          mass: 1
        }).start((r: any) => {
          log.push(r.finished);
          done();
        })
      );
      return [
        log,
        initial,
        seen[seen.length - 1],
        seen.some((x: any) => x > 0 && x < 1),
        seen.some((x: any) => x > 1)
      ];
    }
  },
  {
    id: "Animated.spring.clamp",
    covers: ["Animated.spring"],
    run: async () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [],
        seen: any[] = [];
      v.addListener((e: any) => seen.push(e.value));
      await new Promise((done: any) =>
        R.Animated.spring(v, {
          useNativeDriver: false,
          toValue: 1,
          speed: 60,
          bounciness: 12,
          overshootClamping: true
        }).start((r: any) => {
          log.push(r.finished);
          done();
        })
      );
      return [log, seen[seen.length - 1]];
    }
  },
  {
    id: "Animated.spring.errors",
    covers: ["Animated.spring"],
    run: () => {
      const v: any = new R.Animated.Value(0);
      return [
        { tension: 1, speed: 2 },
        { stiffness: -1 },
        { damping: -1 },
        { mass: -1 },
        { stiffness: 1, tension: 1 }
      ].map((c: any) =>
        fails(() =>
          R.Animated.spring(v, { toValue: 1, useNativeDriver: false, ...c }).start()
        )
      );
    }
  },
  {
    id: "Animated.decay",
    covers: ["Animated.decay"],
    run: async () => {
      const v: any = new R.Animated.Value(0),
        log: any[] = [],
        seen: any[] = [];
      v.addListener((e: any) => seen.push(e.value));
      await new Promise((done: any) =>
        R.Animated.decay(v, {
          useNativeDriver: false,
          velocity: 0.5,
          deceleration: 0.97
        }).start((r: any) => {
          log.push(r.finished);
          done();
        })
      );
      return [log, Math.abs(seen[seen.length - 1] - 0.5 / 0.03) < 1];
    }
  },
  {
    id: "Animated.tracking",
    covers: ["Animated.timing"],
    run: async () => {
      const a: any = new R.Animated.Value(3),
        v: any = new R.Animated.Value(0);
      R.Animated.timing(v, { toValue: a, duration: 0, useNativeDriver: false }).start();
      const f: any = v.__getValue();
      a.setValue(7);
      await wait(30);
      return [f, v.__getValue()];
    }
  },
  {
    id: "Animated.vector",
    covers: ["Animated.timing", "Animated.ValueXY"],
    run: async () => {
      const v: any = new R.Animated.ValueXY({ x: 0, y: 0 }),
        log: any[] = [];
      R.Animated.timing(v, {
        toValue: { x: 3, y: 4 },
        duration: 0,
        useNativeDriver: false
      }).start((r: any) => log.push(r.finished));
      await wait(30);
      return [v.__getValue(), log];
    }
  },
  {
    id: "Animated.sequence.steps",
    covers: ["Animated.sequence"],
    run: () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.sequence([mk(1), mk(2), mk(3)]);
      s.start((r: any) => log.push(r.finished));
      ends[1]({ finished: true });
      s.stop();
      s.reset();
      s.start();
      return log;
    }
  },
  {
    id: "Animated.parallel.stop",
    covers: ["Animated.parallel"],
    run: () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.parallel([mk(1), mk(2), mk(3)]);
      s.start((r: any) => log.push(r.finished));
      ends[2]({ finished: false });
      return log;
    }
  },
  {
    id: "Animated.parallel.alone",
    covers: ["Animated.parallel"],
    run: () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.parallel([mk(1), mk(2)], { stopTogether: false });
      s.start((r: any) => log.push(r.finished));
      ends[2]({ finished: false });
      ends[1]({ finished: true });
      s.reset();
      return log;
    }
  },
  {
    id: "Animated.loop",
    covers: ["Animated.loop"],
    run: () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.loop(mk(1), { iterations: 2 });
      s.start((r: any) => log.push(r.finished));
      ends[1]({ finished: true });
      ends[1]({ finished: true });
      return log;
    }
  },
  {
    id: "Animated.loop.keep",
    covers: ["Animated.loop"],
    run: () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.loop(mk(1), { resetBeforeIteration: false });
      s.start((r: any) => log.push(r.finished));
      ends[1]({ finished: true });
      s.stop();
      s.reset();
      return log;
    }
  },
  {
    id: "Animated.stagger.order",
    covers: ["Animated.stagger"],
    run: async () => {
      const log: any[] = [],
        ends: any = {};
      const mk = (n: any) => ({
        start(cb: any) {
          log.push("start" + n);
          ends[n] = cb;
        },
        stop() {
          log.push("stop" + n);
          ends[n] && ends[n]({ finished: false });
        },
        reset() {
          log.push("reset" + n);
        },
        _startNativeLoop() {},
        _isUsingNativeDriver() {
          return false;
        }
      });
      const s: any = R.Animated.stagger(200, [mk(1), mk(2)]);
      s.start();
      await wait(10);
      log.push("first");
      await wait(300);
      return log;
    }
  },
  {
    id: "Animated.delay.wait",
    covers: ["Animated.delay"],
    run: async () => {
      const log: any[] = [];
      R.Animated.delay(30).start((r: any) => log.push(r.finished));
      await wait(5);
      log.push("waiting");
      await wait(80);
      return log;
    }
  },
  {
    id: "Animated.forkEvent",
    covers: ["Animated.forkEvent", "Animated.unforkEvent"],
    run: () => {
      const log: any[] = [],
        x: any = new R.Animated.Value(0);
      const f: any = R.Animated.forkEvent(
        (e: any) => log.push("a" + e),
        (e: any) => log.push("b" + e)
      );
      f(1);
      const only: any = (e: any) => log.push("c" + e);
      log.push(R.Animated.forkEvent(null, only) === only);
      log.push(R.Animated.unforkEvent(f, only) ?? "none");
      return log;
    }
  },
  {
    id: "Animated.event.many",
    covers: ["Animated.event"],
    run: () => {
      const x: any = new R.Animated.Value(0),
        y: any = new R.Animated.Value(0);
      const h: any = R.Animated.event([null, { dx: x, dy: y }], {
        useNativeDriver: false
      });
      h({}, { dx: 3, dy: 4 });
      return [x.__getValue(), y.__getValue()];
    }
  }
];
