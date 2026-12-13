import type { Probe } from "../components/run.ts";

export const updates: Probe[] = [
  {
    id: "activity-disconnect-and-reconnect-effects",
    feature: "Activity",
    imports: ["useEffect", "useState"],
    source: `let live = 0;
      function Item() {
        useEffect(() => { live++; return () => { live--; }; }, []);
        return <p>Listening</p>;
      }
      function App() {
        const [hidden, hide] = useState(false);
        const [count, report] = useState(-1);
        return <div><Activity mode={hidden ? "hidden" : "visible"}><Item /></Activity>
          <button id="hide" onClick={() => hide(!hidden)}>Toggle</button>
          <button id="probe" onClick={() => report(live)}>{count}</button></div>;
      }`,
    steps: ["#probe", "#hide", "#probe", "#hide", "#probe"],
    expected: ["-1", "1", "1", "0", "0", "1"]
  },
  {
    id: "children-map-preserves-index-through-empty-slots",
    feature: "Children",
    source: `function App() {
      const labels = Children.map(["a", null, ["b", false]], (child, i) => child ? child + i : null);
      return <p id="probe">{labels!.join("/")}</p>;
    }`,
    expected: ["a0/b2"]
  },
  {
    id: "fragment-key-resets-child",
    feature: "Fragment",
    imports: ["useState"],
    child: `() => {
      const [count, set] = useState(0);
      return <button id="probe" onClick={() => set(count + 1)}>{count}</button>;
    }`,
    source: `function App() {
      const [key, next] = useState(1);
      return <div><Fragment key={key}><Row /></Fragment><button id="next" onClick={() => next(key + 1)}>Next</button></div>;
    }`,
    steps: ["#probe", "#next", "#probe"],
    expected: ["0", "1", "0", "1"]
  },
  {
    id: "nested-profiler-children-and-siblings",
    feature: "Profiler",
    source: `function App() {
      return <ul id="probe"><Profiler id="outer" onRender={() => {}}>
        <li>A</li><Profiler id="inner" onRender={() => {}}><li>B</li></Profiler>
      </Profiler><li>C</li></ul>;
    }`,
    read: (node) =>
      Array.from(node.children, (item) => item.tagName + item.textContent).join("/"),
    expected: ["LIA/LIB/LIC"]
  },
  {
    id: "pure-component-local-state",
    feature: "PureComponent",
    source: `class Counter extends PureComponent {
      state = {count: 1};
      render() { return <button id="probe" onClick={() => this.setState({count: this.state.count * 2})}>{this.state.count}</button>; }
    }
    function App() { return <Counter />; }`,
    steps: ["#probe", "#probe"],
    expected: ["1", "2", "4"]
  },
  {
    id: "production-strict-mode-effect-lifetime",
    feature: "StrictMode",
    imports: ["useEffect", "useState"],
    child: `() => {
      useEffect(() => { events += "open"; return () => { events += "close"; }; }, []);
      return <i>Editor</i>;
    }`,
    source: `let events = "";
      function App() {
        const [open, show] = useState(true);
        const [read, set] = useState("");
        return <div><StrictMode>{open ? <Row /> : null}</StrictMode>
          <button id="close" onClick={() => show(false)}>Close</button>
          <button id="probe" onClick={() => set(events)}>{read}</button></div>;
      }`,
    steps: ["#probe", "#close", "#probe"],
    expected: ["", "open", "open", "openclose"]
  },
  ...["Suspense", "use"].map((feature) => ({
    id:
      feature === "use"
        ? "use-shared-promise-two-readers"
        : "suspense-retry-after-release",
    feature,
    imports: ["Suspense", "use"],
    source: `let release: (value: string) => void;
      const data = new Promise<string>(resolve => { release = resolve; });
      function Reader() { return <b>{use(data)}</b>; }
      function App() {
        return <div><button id="done" onClick={() => release("Ready")}>Release</button>
          <div id="probe"><Suspense fallback={<i>Loading</i>}><Reader />${feature === "use" ? "<Reader />" : ""}</Suspense></div></div>;
      }`,
    steps: ["#done"],
    ready: ["#probe i", "#probe b:last-child"],
    expected: ["Loading", feature === "use" ? "ReadyReady" : "Ready"]
  })),
  {
    id: "view-transition-replace-host-tag",
    feature: "ViewTransition",
    imports: ["useState"],
    source: `function App() {
      const [edit, set] = useState(false);
      return <div><button id="edit" onClick={() => set(!edit)}>Edit</button>
        <div id="probe"><ViewTransition name="editor">{edit ? <input defaultValue="Memo" /> : <p>Memo</p>}</ViewTransition></div></div>;
    }`,
    read: (node) => node.firstElementChild!.tagName,
    steps: ["#edit", "#edit"],
    expected: ["P", "INPUT", "P"]
  },
  {
    id: "transition-type-scope",
    feature: "addTransitionType",
    imports: ["startTransition", "ViewTransition", "useState"],
    source: `function App() {
      const [n, set] = useState(0);
      const [label, record] = useState("initial");
      return <div><ViewTransition onUpdate={(_view: unknown, names: string[]) => record(names.join(","))}>
        <button id="go" onClick={() => startTransition(() => {
          addTransitionType(n === 0 ? "forward" : "back"); set(n + 1);
        })}>{n}</button>
      </ViewTransition><p id="probe" data-type={label}>{label}</p></div>;
    }`,
    steps: ["#go", "#go"],
    ready: ["#go", '[data-type="forward"]', '[data-type="back"]'],
    expected: ["initial", "forward", "back"]
  },
  {
    id: "client-cache-object-identity-across-updates",
    feature: "cache",
    imports: ["useState"],
    source: `const make = cache(() => ({value: 1}));
      const first = make();
      function App() {
        const [n, set] = useState(0);
        return <button id="probe" onClick={() => set(n + 1)}>{make() === first ? "reused" : "new" + n}</button>;
      }`,
    steps: ["#probe"],
    expected: ["new0", "new1"]
  },
  {
    id: "cache-signal-inside-event",
    feature: "cacheSignal",
    imports: ["useState"],
    source: `function App() {
      const [label, set] = useState("idle");
      return <button id="probe" onClick={() => set(cacheSignal() === null ? "none" : "active")}>{label}</button>;
    }`,
    steps: ["#probe"],
    expected: ["idle", "none"]
  },
  {
    id: "clone-replace-handler-keep-children",
    feature: "cloneElement",
    imports: ["useState"],
    source: `function App() {
      const [log, set] = useState("");
      const original = <button id="first" onClick={() => set(log + "A")}>Go</button>;
      const copy = cloneElement(original, {id:"other", onClick:() => set(log + "B")});
      return <div id="probe">{original}{copy}{log}</div>;
    }`,
    steps: ["#other", "#first"],
    expected: ["GoGo", "GoGoB", "GoGoBA"]
  },
  {
    id: "nested-provider-restores-outer-consumer",
    feature: "createContext",
    source: `const Theme = createContext("default");
      function App() {
        return <div id="probe"><Theme.Provider value="outer">
          <Theme.Provider value="inner"><Theme.Consumer>{(value: string) => <b>{value}</b>}</Theme.Consumer></Theme.Provider>
          <Theme.Consumer>{(value: string) => <i>{value}</i>}</Theme.Consumer>
        </Theme.Provider></div>;
      }`,
    expected: ["innerouter"]
  },
  {
    id: "element-function-component-children",
    feature: "createElement",
    source: `function Label(props: any) { return <strong id="probe">{props.title}{props.children}</strong>; }
      function App() { return createElement(Label, {title: "Run"}, <i>now</i>); }`,
    expected: ["Runnow"]
  },
  ...["createRef", "forwardRef"].map((feature) => ({
    id:
      feature === "createRef"
        ? "object-ref-cleared-on-remove"
        : "forwarded-ref-cleared-on-remove",
    feature,
    imports: ["createRef", "useState"],
    source: `const field = createRef();
      ${feature === "forwardRef" ? "const Editor = forwardRef((_props: any, ref: any) => <input ref={ref} />);" : ""}
      function App() {
        const [visible, show] = useState(true);
        const [value, report] = useState("init");
        return <div>{visible ? <${feature === "forwardRef" ? "Editor" : "input"} ref={field} /> : null}
          <button id="remove" onClick={() => show(false)}>Remove</button>
          <button id="probe" onClick={() => report(field.current === null ? "clear" : "attached")}>{value}</button></div>;
      }`,
    steps: ["#probe", "#remove", "#probe"],
    expected: ["init", "attached", "attached", "clear"]
  })),
  {
    id: "element-check-rejects-props-lookalike",
    feature: "isValidElement",
    imports: ["Fragment"],
    source: `function App() {
      const imitation = {type: "p", props: {children:"test"}, key: null};
      return <p id="probe">{isValidElement(<Fragment />) && !isValidElement(imitation) ? "distinct" : "confused"}</p>;
    }`,
    expected: ["distinct"]
  },
  {
    id: "lazy-remount-reuses-loader",
    feature: "lazy",
    imports: ["Suspense", "useState"],
    source: `let loads = 0;
      const Panel = lazy(() => { loads++; return Promise.resolve({default: () => <b>{loads}</b>}); });
      function App() {
        const [shown, show] = useState(true);
        return <div><button id="toggle" onClick={() => show(!shown)}>Toggle</button>
          <p id="probe"><Suspense fallback="Loading">{shown ? <Panel /> : "closed"}</Suspense></p></div>;
      }`,
    steps: ["#toggle", "#toggle"],
    ready: ["#probe b", "", "#probe b"],
    expected: ["1", "closed", "1"]
  },
  {
    id: "memo-custom-comparator",
    feature: "memo",
    imports: ["useState"],
    source: `const Label = memo((props: any) => <span>{props.n}</span>, (before: any, after: any) => before.n % 2 === after.n % 2);
      function App() {
        const [n, set] = useState(0);
        return <button id="probe" onClick={() => set(n === 0 ? 2 : 3)}><Label n={n} /></button>;
      }`,
    steps: ["#probe", "#probe"],
    expected: ["0", "0", "3"]
  }
];
