import type { Probe } from "../components/run.ts";

export const hookUpdates: Probe[] = [
  {
    id: "transition-queued-functional-updates",
    feature: "startTransition",
    imports: ["useState"],
    source: `function App() {
      const [n, set] = useState(1);
      return <button id="probe" data-n={n} onClick={() => startTransition(() => {
        set((v: number) => v + 3); set((v: number) => v * 2);
      })}>{n}</button>;
    }`,
    steps: ["#probe"],
    ready: ["#probe", '[data-n="8"]'],
    expected: ["1", "8"]
  },
  {
    id: "action-state-queue-in-one-transition",
    feature: "useActionState",
    imports: ["startTransition"],
    source: `function App() {
      const [log, dispatch] = useActionState((v: string, part: string) => v + part, "a");
      return <button id="probe" data-log={log} onClick={() => startTransition(() => { dispatch("b"); dispatch("c"); })}>{log}</button>;
    }`,
    steps: ["#probe"],
    ready: ["#probe", '[data-log="abc"]'],
    expected: ["a", "abc"]
  },
  {
    id: "context-explicit-null-overrides-default",
    feature: "useContext",
    imports: ["createContext"],
    source: `const Name = createContext("guest");
      function Reader() { const value = useContext(Name); return <span>{value === null ? "empty" : value}</span>; }
      function App() { return <p id="probe"><Name.Provider value={null}><Reader /></Name.Provider><Reader /></p>; }`,
    expected: ["emptyguest"]
  },
  {
    id: "debug-value-does-not-shift-state-slots",
    feature: "useDebugValue",
    imports: ["useState"],
    source: `function App() {
      const [a, setA] = useState(2);
      const result = useDebugValue(a);
      const [b, setB] = useState(4);
      return <button id="probe" onClick={() => { setA(a + 1); setB(b * 2); }}>
        {result === undefined ? a + "/" + b : "unexpected"}</button>;
    }`,
    steps: ["#probe"],
    expected: ["2/4", "3/8"]
  },
  {
    id: "deferred-value-initial-and-resolved-commit",
    feature: "useDeferredValue",
    imports: ["useLayoutEffect", "useState"],
    source: `let log = "";
      function App() {
        const deferred = useDeferredValue("done", "initial");
        const [seen, record] = useState("");
        useLayoutEffect(() => { log += deferred; record(log); }, [deferred]);
        return <span id="probe" data-seen={seen}>{seen}</span>;
      }`,
    ready: ['[data-seen$="done"]'],
    expected: ["initialdone"]
  },
  {
    id: "effect-event-latest-state-without-resubscribe",
    feature: "useEffectEvent",
    imports: ["useEffect", "useState"],
    source: `let setups = 0;
      function App() {
        const [room, change] = useState(0);
        const [name, rename] = useState("A");
        const [message, record] = useState("");
        const publish = useEffectEvent(() => record(name + setups));
        useEffect(() => { setups++; publish(); }, [room]);
        return <div><button id="name" onClick={() => rename("B")}>Rename</button>
          <button id="room" onClick={() => change(1)}>Move</button><p id="probe">{message}</p></div>;
      }`,
    steps: ["#name", "#room"],
    expected: ["A1", "A1", "B2"]
  },
  {
    id: "id-label-activates-associated-checkbox",
    feature: "useId",
    source: `function App() {
      const id = useId();
      return <div id="probe"><label htmlFor={id}>Accept</label><input id={id} type="checkbox" /></div>;
    }`,
    read: (node) => String(node.querySelector("input")!.checked),
    steps: ["#probe label"],
    expected: ["false", "true"]
  },
  {
    id: "imperative-handle-detaches-at-unmount",
    feature: "useImperativeHandle",
    imports: ["useRef", "useState"],
    child: `(props: any) => {
      useImperativeHandle(props.handle, () => ({value: "ready"}), []);
      return <p>Editor</p>;
    }`,
    source: `function App() {
      const handle = useRef<{value: string}>(null);
      const [shown, show] = useState(true);
      const [label, record] = useState("initial");
      return <div>{shown ? <Row handle={handle} /> : null}
        <button id="hide" onClick={() => show(false)}>Hide</button>
        <button id="probe" onClick={() => record(handle.current ? handle.current.value : "removed")}>{label}</button></div>;
    }`,
    steps: ["#probe", "#hide", "#probe"],
    expected: ["initial", "ready", "ready", "removed"]
  },
  {
    id: "insertion-cleanup-before-new-style",
    feature: "useInsertionEffect",
    imports: ["useLayoutEffect", "useState"],
    source: `let log = "";
      function App() {
        const [n, set] = useState(0);
        const [label, record] = useState("");
        useInsertionEffect(() => { log += "+" + n; return () => { log += "-" + n; }; }, [n]);
        useLayoutEffect(() => record(log), [n]);
        return <button id="probe" onClick={() => set(n + 1)}>{label}</button>;
      }`,
    steps: ["#probe", "#probe"],
    expected: ["+0", "+0-0+1", "+0-0+1-1+2"]
  },
  {
    id: "memo-object-is-nan-and-signed-zero",
    feature: "useMemo",
    imports: ["useState"],
    source: `let calls = 0;
      function App() {
        const [n, set] = useState(0);
        const value = n < 2 ? NaN : n === 2 ? 0 : -0;
        const count = useMemo(() => ++calls, [value]);
        return <button id="probe" onClick={() => set(n + 1)}>{count}</button>;
      }`,
    steps: ["#probe", "#probe", "#probe"],
    expected: ["1", "1", "2", "3"]
  },
  {
    id: "optimistic-rebase-and-commit",
    feature: "useOptimistic",
    imports: ["startTransition", "useState"],
    source: `let finish: () => void;
      function App() {
        const [base, set] = useState(1);
        const [shown, add] = useOptimistic(base, (a: number, b: number) => a + b);
        return <div><button id="go" onClick={() => startTransition(async () => {
          add(3); await new Promise<void>(resolve => { finish = resolve; });
        })}>Start</button><button id="base" onClick={() => set(10)}>Update</button>
        <button id="done" onClick={() => finish()}>Settle</button><p id="probe" data-value={shown}>{shown}</p></div>;
      }`,
    steps: ["#go", "#base", "#done"],
    ready: ["#probe", '[data-value="4"]', '[data-value="13"]', '[data-value="10"]'],
    expected: ["1", "4", "13", "10"]
  },
  {
    id: "reducer-dispatch-order-with-reset",
    feature: "useReducer",
    source: `function App() {
      const [log, send] = useReducer((before: string, action: string) => action === "clear" ? "" : before + action, "old");
      return <button id="probe" onClick={() => { send("x"); send("clear"); send("a"); send("b"); }}>{log}</button>;
    }`,
    steps: ["#probe"],
    expected: ["old", "ab"]
  },
  {
    id: "transition-overlap-await-both",
    feature: "useTransition",
    source: `let first: () => void;
      let second: () => void;
      function App() {
        const [pending, start] = useTransition();
        return <div><button id="go" onClick={() => {
          start(() => new Promise<void>(resolve => { first = resolve; }));
          start(() => new Promise<void>(resolve => { second = resolve; }));
        }}>Start</button><button id="a" onClick={() => first()}>A</button>
        <button id="b" onClick={() => second()}>B</button>
        <p id="probe" data-state={pending ? "busy" : "idle"}>{pending ? "busy" : "idle"}</p></div>;
      }`,
    steps: ["#go", "#a", "#b"],
    ready: ["#probe", '[data-state="busy"]', "", '[data-state="idle"]'],
    expected: ["idle", "busy", "busy", "idle"]
  }
];
