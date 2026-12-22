import { updates } from "./updates.ts";
import { hookUpdates } from "./hook-updates.ts";
import { lifecycle } from "./lifecycle.ts";
import { components } from "./components.ts";
import { hooks } from "./hooks.ts";
import { entryCases } from "./entries.ts";
import type { Probe } from "../components/run.ts";

export const cases: Probe[] = [
  ...components,
  ...hooks,
  ...lifecycle,
  ...updates,
  ...hookUpdates,
  ...entryCases,
  {
    id: "state-replace-slide-key",
    feature: "useState",
    child: `(props: {name: string}) => {
      const [n, set] = useState(0);
      return <button id="vote" onClick={() => set(n + 1)}>{props.name + n}</button>;
    }`,
    source: `function App() {
      const [slide, select] = useState("a");
      return <div id="probe"><Row key={slide} name={slide}/>
        <button id="next" onClick={() => select(slide === "a" ? "b" : "a")}>Next</button></div>;
    }`,
    steps: ["#vote", "#next", "#vote", "#next"],
    expected: ["a0Next", "a1Next", "b0Next", "b1Next", "a0Next"]
  },
  {
    id: "state-lazy-and-queued",
    feature: "useState",
    source: `let initializations = 0;
      function App() {
        const [n, set] = useState(() => { initializations++; return 3; });
        return <button id="probe" onClick={() => {
          set((v: number) => v + 1);
          set((v: number) => v * 2);
        }}>{n + "/" + initializations}</button>;
      }`,
    steps: ["#probe", "#probe"],
    expected: ["3/1", "8/1", "18/1"]
  },
  {
    id: "state-keyed-siblings",
    feature: "useState",
    child: `(props: {name: string}) => {
      const [n, set] = useState(0);
      return <button id={props.name} onClick={() => set(n + 1)}>{props.name + n}</button>;
    }`,
    source: `function App() {
      const [reverse, flip] = useState(false);
      const first = reverse ? "b" : "a";
      const last = reverse ? "a" : "b";
      return <div id="probe"><Row key={first} name={first} /><Row key={last} name={last} />
        <button id="swap" onClick={() => flip(!reverse)}>Swap</button></div>;
    }`,
    steps: ["#a", "#swap", "#a", "#b"],
    expected: ["a0b0Swap", "a1b0Swap", "b0a1Swap", "b0a2Swap", "b1a2Swap"]
  },
  {
    id: "reducer-init-and-dispatch",
    feature: "useReducer",
    source: `function App() {
      const [n, dispatch] = useReducer((v: number, action: number) => v - action,
        5, (start: number) => start * 3);
      return <button id="probe" onClick={() => dispatch(4)}>{n}</button>;
    }`,
    steps: ["#probe", "#probe"],
    expected: ["15", "11", "7"]
  },
  {
    id: "ref-persist-across-renders",
    feature: "useRef",
    imports: ["useState"],
    source: `function App() {
      const [n, set] = useState(0);
      const ref = useRef(2);
      return <button id="probe" onClick={() => { ref.current *= 3; set(n + 1); }}>
        {n + "/" + ref.current}
      </button>;
    }`,
    steps: ["#probe", "#probe"],
    expected: ["0/2", "1/6", "2/18"]
  },
  {
    id: "memo-skip-and-invalidate",
    feature: "useMemo",
    imports: ["useState"],
    source: `let calls = 0;
      function App() {
        const [n, set] = useState(0);
        const dep = n >= 2;
        const v = useMemo(() => { calls++; return dep ? 17 : 4; }, [dep]);
        return <button id="probe" onClick={() => set(n + 1)}>{v + "/" + calls}</button>;
      }`,
    steps: ["#probe", "#probe"],
    expected: ["4/1", "4/1", "17/2"]
  },
  {
    id: "callback-capture-by-dependency",
    feature: "useCallback",
    imports: ["useState"],
    source: `function App() {
      const [n, set] = useState(0);
      const read = useCallback(() => n, [n >= 2]);
      return <button id="probe" onClick={() => set(n + 1)}>{n + "/" + read()}</button>;
    }`,
    steps: ["#probe", "#probe"],
    expected: ["0/0", "1/0", "2/2"]
  },
  {
    id: "id-stable-and-distinct",
    feature: "useId",
    imports: ["useState", "useRef"],
    source: `function App() {
      const [n, set] = useState(0);
      const a = useId();
      const b = useId();
      const original = useRef(a);
      return <button id="probe" onClick={() => set(n + 1)}>
        {a !== b && a === original.current && a.length > 0 ? "stable" + n : "invalid"}
      </button>;
    }`,
    steps: ["#probe"],
    expected: ["stable0", "stable1"]
  },
  {
    id: "create-ref-fresh-and-null",
    feature: "createRef",
    source: `function App() {
      const a = createRef();
      const b = createRef();
      a.current = 9;
      return <p id="probe">{a !== b && b.current === null ? a.current : -1}</p>;
    }`,
    expected: ["9"]
  },
  {
    id: "element-props-and-child",
    feature: "createElement",
    source: `function App() {
      return createElement("button", {id: "probe", type: "submit", key: 9}, "Send");
    }`,
    read: (node) =>
      [
        node.tagName,
        node.getAttribute("type"),
        node.textContent,
        node.hasAttribute("key")
      ].join("/"),
    expected: ["BUTTON/submit/Send/false"]
  },
  {
    id: "clone-preserve-and-override",
    feature: "cloneElement",
    imports: ["createElement"],
    source: `function App() {
      const original = createElement("button", {id: "before", type:"submit"}, "Old");
      const copy = cloneElement(original, {id:"after"}, "New");
      return <div id="probe">{original}{copy}</div>;
    }`,
    read: (node) =>
      Array.from(
        node.querySelectorAll("button"),
        (n) => n.id + ":" + n.type + ":" + n.textContent
      ).join("/"),
    expected: ["before:submit:Old/after:submit:New"]
  },
  {
    id: "distinguish-elements-and-children",
    feature: "isValidElement",
    source: `function App() {
      const node = <span>Example</span>;
      return <p id="probe">{isValidElement(node) && !isValidElement([node]) &&
        !isValidElement("text") && !isValidElement(null) ? "element only" : "invalid"}</p>;
    }`,
    expected: ["element only"]
  },
  {
    id: "context-through-wrapper-component",
    feature: "useContext",
    imports: ["createContext", "useState"],
    child: `() => <i>{String(useContext(Theme))}</i>`,
    source: `const Theme = createContext("default");
    function Wrapper(props: any) {
      const [theme] = useState("wrapped");
      return <Theme.Provider value={theme}>{props.children}</Theme.Provider>;
    }
    function App() {
      return <div id="probe"><Wrapper><Row/></Wrapper>/<Row/></div>;
    }`,
    expected: ["wrapped/default"]
  },
  {
    id: "fragment-no-wrapper",
    feature: "Fragment",
    source: `function App() {
      return <div id="probe"><Fragment><span>A</span><span>B</span></Fragment></div>;
    }`,
    read: (node) =>
      Array.from(node.children, (n) => n.tagName + n.textContent).join("/"),
    expected: ["SPANA/SPANB"]
  },
  {
    id: "effect-after-mount",
    feature: "useEffect",
    imports: ["useState"],
    source: `function App() {
      const [status, set] = useState("initial");
      useEffect(() => { set("mounted"); }, []);
      return <p id="probe">{status}</p>;
    }`,
    expected: ["mounted"]
  }
];
