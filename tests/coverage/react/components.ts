import type { Probe } from "../components/run.ts";

export const components: Probe[] = [
  {
    id: "activity-hide-restore-state",
    feature: "Activity",
    imports: ["useState"],
    source: `function Counter() {
      const [n,set] = useState(1);
      return <button id="count" onClick={() => set(n+1)}>{n}</button>;
    }
    function App() {
      const [hidden,hide] = useState(false);
      return <div id="probe"><button id="toggle" onClick={()=>hide(!hidden)}>Toggle</button>
        <Activity mode={hidden ? "hidden" : "visible"}><Counter /></Activity></div>;
    }`,
    read: (node) => {
      const button = node.querySelector<HTMLElement>("#count");
      return button && button.offsetWidth > 0 ? button.textContent! : "hidden";
    },
    steps: ["#count", "#toggle", "#toggle"],
    expected: ["1", "2", "hidden", "2"]
  },
  {
    id: "children-flatten-empty-slots",
    feature: "Children",
    source: `function App() {
      const items = ["a", [null, "b"], false, "c"];
      return <div id="probe">{Children.count(items) + "/" + Children.toArray(items).join(":")}</div>;
    }`,
    expected: ["5/a:b:c"]
  },
  {
    id: "class-state-merge",
    feature: "Component",
    source: `class Counter extends Component {
      state = {name: "Count", n: 3};
      render() { return <button id="probe" onClick={() => this.setState({n: this.state.n + 2})}>
        {this.state.name + this.state.n}</button>; }
    }
    function App() { return <Counter />; }`,
    steps: ["#probe"],
    expected: ["Count3", "Count5"]
  },
  {
    id: "production-profiler",
    feature: "Profiler",
    imports: ["useState"],
    source: `let reports=0;
      function App() {
        const [value,set] = useState(1);
        return <Profiler id="view" onRender={()=>reports++}>
          <button id="probe" onClick={()=>set(value+1)}>{value+"/"+reports}</button>
        </Profiler>;
      }`,
    steps: ["#probe"],
    expected: ["1/0", "2/0"]
  },
  ...["PureComponent", "memo"].map((feature) => ({
    feature,
    id: feature === "memo" ? "memo-prop-equality" : "pure-class-prop-equality",
    imports: ["useState"],
    source: `let calls=0;
      ${feature === "memo" ? `const Label=memo((p: {value: number})=> <span>{p.value+"/"+(++calls)}</span>);` : `class Label extends PureComponent { render() { return <span>{this.props.value+"/"+(++calls)}</span>; } }`}
      function App() {
        const [n,set]=useState(0);
        return <button id="probe" onClick={()=>set(n+1)}><Label value={n < 2 ? 1 : 2} /></button>;
      }`,
    steps: ["#probe", "#probe"],
    expected: ["1/1", "1/1", "2/2"]
  })),
  {
    id: "strict-mode-production-render",
    feature: "StrictMode",
    source: `let calls = 0;
      function Child(){ calls++; return <p>{calls}</p>; }
      function App(){ return <section id="probe"><StrictMode><Child /></StrictMode></section>; }`,
    read: (node) => node.firstElementChild?.tagName + "/" + node.textContent,
    expected: ["P/1"]
  },
  {
    id: "suspense-pending-boundary",
    feature: "Suspense",
    source: `const pending = new Promise(() => {});
      function Wait(){ throw pending; }
      function App(){ return <Suspense fallback={<p id="probe">Loading</p>}><Wait /></Suspense>; }`,
    expected: ["Loading"]
  },
  {
    id: "view-transition-single-child",
    feature: "ViewTransition",
    imports: ["useState"],
    source: `function App(){
      const [value,set]=useState("A");
      return <div id="probe"><ViewTransition name="panel"><button onClick={()=>set("B")}>{value}</button></ViewTransition></div>;
    }`,
    read: (node) => node.firstElementChild?.tagName + "/" + node.textContent,
    steps: ["#probe button"],
    expected: ["BUTTON/A", "BUTTON/B"]
  },
  {
    id: "transition-types-deduplicate",
    feature: "addTransitionType",
    imports: ["useState", "startTransition", "ViewTransition"],
    source: `function App(){
      const [n,set]=useState(1);
      const [types,record]=useState("init");
      return <div><ViewTransition onUpdate={(_view: unknown, names: string[])=>record(names.join(","))}>
        <button id="go" onClick={()=>startTransition(()=>{ addTransitionType("slide"); addTransitionType("next"); addTransitionType("slide"); set(n+1); })}>{n}</button>
      </ViewTransition><p id="probe" data-ready={types}>{types}</p></div>;
    }`,
    steps: ["#go"],
    ready: ["#go", '[data-ready="slide,next"]'],
    expected: ["init", "slide,next"]
  },
  {
    id: "client-cache-independent-calls",
    feature: "cache",
    source: `let calls = 0;
      const read = cache((n: number) => { calls++; return n * calls; });
      function App(){ return <p id="probe">{read(5)+"/"+read(5)}</p>; }`,
    expected: ["5/10"]
  },
  {
    id: "cache-signal-outside-server",
    feature: "cacheSignal",
    source: `function App(){ return <p id="probe">{cacheSignal() === null ? "none" : "active"}</p>; }`,
    expected: ["none"]
  },
  {
    id: "context-default-and-provider",
    feature: "createContext",
    source: `const Theme=createContext("light");
      function App(){return <div id="probe"><Theme.Consumer>{(v: string)=><b>{v}</b>}</Theme.Consumer>
      <Theme.Provider value="dark"><Theme.Consumer>{(v: string)=><i>{v}</i>}</Theme.Consumer></Theme.Provider></div>;}`,
    expected: ["lightdark"]
  },
  {
    id: "forward-input-ref",
    feature: "forwardRef",
    imports: ["useRef"],
    source: `const Field=forwardRef((_props: any, ref: any)=><input ref={ref} id="field" />);
      function App(){const input=useRef<{ focus: () => void }>(null); return <div id="probe"><Field ref={input}/><button onClick={()=>input.current!.focus()}>Focus</button></div>;}`,
    read: (node) => String(node.querySelector("input") === document.activeElement),
    steps: ["#probe button"],
    expected: ["false", "true"]
  },
  {
    id: "lazy-resolve-once",
    feature: "lazy",
    imports: ["Suspense"],
    source: `let requests=0;
      const Item=lazy(()=> { requests++; return Promise.resolve({default: ()=><b>{requests}</b>}); });
      function App(){return <div id="probe"><Suspense fallback="Loading"><Item /><Item /></Suspense></div>;}`,
    ready: ["#probe b + b"],
    expected: ["11"]
  },
  {
    id: "transition-state-update",
    feature: "startTransition",
    imports: ["useState"],
    source: `function App(){ const [n,set]=useState(1); return <button id="probe" data-count={n} onClick={()=>startTransition(()=>set(n*3))}>{n}</button>; }`,
    steps: ["#probe"],
    ready: ["#probe", '[data-count="3"]'],
    expected: ["1", "3"]
  }
];
