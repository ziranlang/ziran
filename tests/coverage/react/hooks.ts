import type { Probe } from "../components/run.ts";

export const hooks: Probe[] = [
  ...["use", "useContext"].map((feature) => ({
    feature,
    id: feature === "use" ? "conditional-context-read" : "context-provider-updates",
    imports: ["createContext", "useState"],
    source: `const Language = createContext("en");
      function Reader(props:{active:boolean}) {
        return <span>{${feature === "use" ? 'props.active ? use(Language) : "idle"' : "useContext(Language)"}}</span>;
      }
      function App(){const [on,set]=useState(false);
        return <button id="probe" onClick={()=>set(!on)}><Language.Provider value={on?"fr":"es"}><Reader active={on}/></Language.Provider><Reader active={true}/></button>;
      }`,
    steps: ["#probe"],
    expected: [feature === "use" ? "idleen" : "esen", "fren"]
  })),
  {
    feature: "useActionState",
    id: "action-state-accumulate",
    imports: ["startTransition"],
    source: `function App(){const [n, dispatch, pending]=useActionState((v:number,delta:number)=>v+delta,2);
      return <button id="probe" data-value={n} onClick={()=>startTransition(()=>dispatch(3))}>{pending?"pending":n}</button>;}`,
    steps: ["#probe", "#probe"],
    ready: ["#probe", '[data-value="5"]', '[data-value="8"]'],
    expected: ["2", "5", "8"]
  },
  {
    feature: "useDebugValue",
    id: "debug-format-lazy-in-production",
    source: `let calls=0;
      function useName(){useDebugValue("name",(name:string)=>{calls++;return name;});return calls;}
      function App(){return <p id="probe">{useName()}</p>;}`,
    expected: ["0"]
  },
  {
    feature: "useDeferredValue",
    id: "deferred-value-catches-up",
    imports: ["useState"],
    source: `function App(){const [n,set]=useState(1);const lag=useDeferredValue(n);
      return <button id="probe" data-lag={lag} onClick={()=>set(n+3)}>{n+"/"+lag}</button>;}`,
    steps: ["#probe"],
    ready: ["#probe", '[data-lag="4"]'],
    expected: ["1/1", "4/4"]
  },
  {
    feature: "useEffectEvent",
    id: "effect-event-read-latest",
    imports: ["useEffect", "useState"],
    source: `function App(){const [n,set]=useState(1);const [seen,record]=useState(0);
      const onValue=useEffectEvent(()=>record(n*2));useEffect(()=>{onValue();},[n]);
      return <button id="probe" data-seen={seen} onClick={()=>set(n+1)}>{seen}</button>;}`,
    steps: ["#probe"],
    ready: ['[data-seen="2"]', '[data-seen="4"]'],
    expected: ["2", "4"]
  },
  {
    feature: "useImperativeHandle",
    id: "imperative-handle-update",
    imports: ["useRef", "useState"],
    source: `function App(){const handle=useRef<{ read: () => number }>(null);const [n,set]=useState(1);
      useImperativeHandle(handle,()=>({read:()=>n*4}),[n]);
      return <button id="probe" onClick={()=>set(handle.current!.read())}>{n}</button>;}`,
    steps: ["#probe", "#probe"],
    expected: ["1", "4", "16"]
  },
  {
    feature: "useInsertionEffect",
    id: "insert-before-layout",
    imports: ["useLayoutEffect", "useState"],
    source: `let phase="";
      function App(){const [label,set]=useState("");
        useInsertionEffect(()=>{phase="insert";},[]);
        useLayoutEffect(()=>{set(phase+"-layout");},[]);
        return <span id="probe">{label}</span>;}`,
    expected: ["insert-layout"]
  },
  {
    feature: "useLayoutEffect",
    id: "layout-cleanup-before-setup",
    imports: ["useState"],
    source: `let trace="";
      function App(){const [n,set]=useState(0);const [label,record]=useState("");
        useLayoutEffect(()=>{trace+="+"+n;record(trace);return ()=>{trace+="-"+n;};},[n]);
        return <button id="probe" onClick={()=>set(n+1)}>{label}</button>;}`,
    steps: ["#probe"],
    expected: ["+0", "+0-0+1"]
  },
  {
    feature: "useOptimistic",
    id: "optimistic-pending-and-rollback",
    imports: ["startTransition"],
    source: `let finish:()=>void;
      function App(){const [n,add]=useOptimistic(2,(a:number,b:number)=>a+b);
        return <div><button id="probe" data-value={n} onClick={()=>startTransition(async()=>{add(3);await new Promise<void>(resolve=>{finish=resolve;});})}>{n}</button>
        <button id="finish" onClick={()=>finish()}>Finish</button></div>;}`,
    steps: ["#probe", "#finish"],
    ready: ["#probe", '[data-value="5"]', '[data-value="2"]'],
    expected: ["2", "5", "2"]
  },
  {
    feature: "useSyncExternalStore",
    id: "external-store-notify",
    source: `let current=4;let listener:()=>void;
      function subscribe(update:()=>void){listener=update;return ()=>{listener=()=>{};};}
      function App(){const n=useSyncExternalStore(subscribe,()=>current);
        return <button id="probe" onClick={()=>{current+=3;listener();}}>{n}</button>;}`,
    steps: ["#probe", "#probe"],
    expected: ["4", "7", "10"]
  },
  {
    feature: "useTransition",
    id: "transition-pending-and-complete",
    source: `let finish:()=>void;
      function App(){const [pending,start]=useTransition();
        return <div><button id="probe" data-state={pending?"busy":"idle"} onClick={()=>start(()=>new Promise<void>(resolve=>{finish=resolve;}))}>{pending?"Working":"Ready"}</button>
        <button id="finish" onClick={()=>finish()}>Finish</button></div>;}`,
    steps: ["#probe", "#finish"],
    ready: ["#probe", '[data-state="busy"]', '[data-state="idle"]'],
    expected: ["Ready", "Working", "Ready"]
  }
];
