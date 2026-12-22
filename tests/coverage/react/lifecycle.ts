import type { Probe } from "../components/run.ts";

// Sample after the preceding commit. Reading the log during render would miss
// cleanup on removal and would conflate setup order with paint timing.
export const lifecycle: Probe[] = [
  {
    id: "effect-dependencies-remove-and-remount",
    feature: "useEffect",
    imports: ["useState"],
    child: `(props: {room: string}) => {
      useEffect(() => {
        log += "+" + props.room;
        return () => { log += "-" + props.room; };
      }, [props.room]);
      return <span>{props.room}</span>;
    }`,
    source: `let log = "";
      function App() {
        const [room, change] = useState("A");
        const [visible, show] = useState(true);
        const [events, sample] = useState("");
        return <div>
          {visible ? <Row room={room} /> : null}
          <button id="switch" onClick={() => change("B")}>Switch</button>
          <button id="toggle" onClick={() => show(!visible)}>Toggle</button>
          <button id="read" onClick={() => sample(log)}>Read</button>
          <p id="probe">{events}</p>
        </div>;
      }`,
    steps: [
      "#read",
      "#read",
      "#switch",
      "#read",
      "#toggle",
      "#read",
      "#toggle",
      "#read"
    ],
    expected: [
      "",
      "+A",
      "+A",
      "+A",
      "+A-A+B",
      "+A-A+B",
      "+A-A+B-B",
      "+A-A+B-B",
      "+A-A+B-B+B"
    ]
  },
  {
    id: "layout-passive-order-on-key-change",
    feature: "useLayoutEffect",
    imports: ["useState", "useEffect"],
    child: `(props: {name: string}) => {
      useLayoutEffect(() => {
        log += "L" + props.name;
        return () => { log += "l" + props.name; };
      }, []);
      useEffect(() => {
        log += "P" + props.name;
        return () => { log += "p" + props.name; };
      }, []);
      return <span>{props.name}</span>;
    }`,
    source: `let log = "";
      function App() {
        const [name, replace] = useState("A");
        const [events, sample] = useState("");
        return <div>
          <Row key={name} name={name} />
          <button id="replace" onClick={() => replace("B")}>Replace</button>
          <button id="read" onClick={() => sample(log)}>Read</button>
          <p id="probe">{events}</p>
        </div>;
      }`,
    steps: ["#read", "#replace", "#read"],
    expected: ["", "LAPA", "LAPA", "LAPAlALBpAPB"]
  },
  {
    id: "store-release-and-resubscribe",
    feature: "useSyncExternalStore",
    imports: ["useState"],
    child: `() => {
      const n = useSyncExternalStore(subscribe, () => value);
      return <span>{n}</span>;
    }`,
    source: `let value = 1;
      let notify = () => {};
      let active = 0;
      function subscribe(update: () => void) {
        active++;
        notify = update;
        return () => { active--; notify = () => {}; };
      }
      function App() {
        const [visible, show] = useState(true);
        const [count, sample] = useState(-1);
        return <div>
          <div id="probe">{visible ? <Row /> : "off"}{"/" + count}</div>
          <button id="toggle" onClick={() => show(!visible)}>Toggle</button>
          <button id="publish" onClick={() => { value++; notify(); sample(active); }}>Publish</button>
        </div>;
      }`,
    steps: ["#publish", "#toggle", "#publish", "#toggle", "#publish"],
    expected: ["1/-1", "2/1", "off/1", "off/0", "3/0", "4/1"]
  },
  {
    id: "callback-ref-cleanup-on-replacement",
    feature: "useCallback",
    imports: ["useState"],
    source: `let log = "";
      function App() {
        const [key, replace] = useState("A");
        const [events, sample] = useState("");
        const attach = useCallback((node: any) => {
          log += node ? "+" : "null";
          return () => { log += "-"; };
        }, []);
        return <div>
          <input key={key} ref={attach} />
          <button id="replace" onClick={() => replace("B")}>Replace</button>
          <button id="read" onClick={() => sample(log)}>Read</button>
          <p id="probe">{events}</p>
        </div>;
      }`,
    steps: ["#read", "#read", "#replace", "#read"],
    expected: ["", "+", "+", "+", "+-+"]
  },
  {
    id: "class-mount-update-unmount",
    feature: "Component",
    imports: ["useState"],
    source: `let log = "";
      class Editor extends Component {
        componentDidMount() { log += "mount"; }
        componentDidUpdate(previous: any) { log += previous.name + this.props.name; }
        componentWillUnmount() { log += "remove"; }
        render() { return <b>{this.props.name}</b>; }
      }
      function App() {
        const [step, next] = useState(0);
        const [events, sample] = useState("");
        return <div>
          {step < 2 ? <Editor name={step === 0 ? "A" : "B"} /> : null}
          <button id="next" onClick={() => next(step + 1)}>Next</button>
          <button id="read" onClick={() => sample(log)}>Read</button>
          <p id="probe">{events}</p>
        </div>;
      }`,
    steps: ["#next", "#next", "#read"],
    expected: ["", "", "", "mountABremove"]
  },
  ...[
    {
      id: "controlled-input-keeps-selection-and-focus",
      feature: "useState",
      source: `function App() {
        const [text, set] = useState("AB");
        return <div id="probe">
          <input id="edit" value={text} onChange={event => set(event.target.value)} />
          <button disabled>Blocked</button><button id="save">{text}</button>
        </div>;
      }`
    },
    {
      id: "ref-read-during-keyboard-edit",
      feature: "useRef",
      imports: ["useState"],
      source: `function App() {
        const [text, set] = useState("AB");
        const input = useRef<{value: string}>(null);
        return <div id="probe">
          <input id="edit" ref={input} value={text} onInput={() => set(input.current!.value)} />
          <button disabled>Blocked</button><button id="save">{text}</button>
        </div>;
      }`
    }
  ].map((probe): Probe => ({
    ...probe,
    read: (node) => {
      const input = node.querySelector("input")!;
      return [
        document.activeElement?.id,
        input.value,
        node.querySelector("#save")?.textContent,
        input.selectionStart
      ].join("/");
    },
    steps: [
      { key: "Tab" },
      { key: "End" },
      { key: "ArrowLeft" },
      { key: "x" },
      { key: "y" },
      { key: "Tab" }
    ],
    expected: [
      "/AB/AB/2",
      "edit/AB/AB/0",
      "edit/AB/AB/2",
      "edit/AB/AB/1",
      "edit/AxB/AxB/2",
      "edit/AxyB/AxyB/3",
      "save/AxyB/AxyB/3"
    ]
  })),
  {
    // The library's JSXFormEvent makes a text onChange receive the event
    // object, so an annotated structural parameter type-checks.
    id: "textarea-change-annotated-form-event",
    feature: "useState",
    source: `function App() {
        const [text, set] = useState("AB");
        return <div>
          <textarea id="edit" rows={3} value={text}
            onChange={(event: { target: { value: string } }) => set(event.target.value)} />
          <p id="probe">{text}</p>
        </div>;
      }`,
    steps: [{ fill: "#edit", value: "ABC" }],
    expected: ["AB", "ABC"]
  },
  {
    id: "pending-request-ignore-stale-result",
    feature: "useEffect",
    imports: ["useState"],
    source: `let finishA = () => {};
      let finishB = () => {};
      function App() {
        const [room, change] = useState("A");
        const [result, show] = useState("loading");
        useEffect(() => {
          let cancelled = false;
          const complete = () => { if (!cancelled) { show(room); } };
          if (room === "A") { finishA = complete; } else { finishB = complete; }
          return () => { cancelled = true; };
        }, [room]);
        return <div>
          <button id="switch" onClick={() => change("B")}>Switch</button>
          <button id="a" onClick={() => finishA()}>Finish A</button>
          <button id="b" onClick={() => finishB()}>Finish B</button>
          <p id="probe">{room + "/" + result}</p>
        </div>;
      }`,
    steps: ["#switch", "#b", "#a"],
    expected: ["A/loading", "B/loading", "B/B", "B/B"]
  }
];
