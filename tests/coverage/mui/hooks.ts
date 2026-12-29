import type { Probe } from "../components/run.ts";
import { expression } from "./classes.ts";

function context(
  feature: string,
  provider: string,
  read: string,
  empty: string
): Probe {
  return {
    feature,
    id: `mui-context-${feature}`,
    imports: read.startsWith("useContext(") ? ["useContext"] : [],
    materialImports: [
      provider.split(".")[0],
      ...(read.startsWith("useContext(") ? [] : [read.split("(")[0]])
    ],
    child: `()=>{const state=${read};return <span>{state == null ? String(state) : String(state.index ?? "empty")}</span>;}`,
    source: `function App(){return <div id="probe"><${provider} value={{index:7}}><Row/></${provider}>/<Row/></div>;}`,
    expected: [`7/${empty}`]
  };
}

export const hooks: Probe[] = [
  ...[
    "ButtonGroupContext",
    "ButtonGroupButtonContext",
    "StepContext",
    "StepperContext"
  ].map((key) =>
    context(
      key,
      key + ".Provider",
      `useContext(${key})`,
      key === "ButtonGroupButtonContext" ? "undefined" : "empty"
    )
  ),
  context("useStepContext", "StepContext.Provider", "useStepContext()", "empty"),
  context(
    "useStepperContext",
    "StepperContext.Provider",
    "useStepperContext()",
    "empty"
  ),
  context(
    "SelectFocusSourceProvider",
    "SelectFocusSourceProvider",
    "useSelectFocusSource()",
    "null"
  ),
  {
    feature: "useSelectFocusSource",
    id: "mui-select-focus-nested",
    materialImports: ["SelectFocusSourceProvider"],
    child: `()=>{const value=useSelectFocusSource();return <span>{String(value)}</span>}`,
    source: `function App(){return <div id="probe"><SelectFocusSourceProvider value="pointer"><Row/>/<SelectFocusSourceProvider value="keyboard"><Row/></SelectFocusSourceProvider>/<Row/></SelectFocusSourceProvider></div>}`,
    expected: ["pointer/keyboard/pointer"]
  },
  {
    feature: "useControlled",
    id: "mui-controlled-click",
    source: `function App(){const [a,setA]=useControlled<number>({controlled:4,default:1,name:"A"});const [b,setB]=useControlled<number>({default:2,name:"B"});return <button id="probe" onClick={()=>{setA(8);setB((n:number)=>n+1);}}>{a}/{b}</button>;}`,
    steps: ["#probe", "#probe"],
    expected: ["4/2", "4/3", "4/4"]
  },
  {
    feature: "useEventCallback",
    id: "mui-event-latest",
    imports: ["useState", "useRef"],
    source: `function App(){const [n,set]=useState(1);const add=useEventCallback(()=>set(n+2));const first=useRef(add);return <button id="probe" onClick={first.current}>{String(first.current===add)}/{n}</button>;}`,
    steps: ["#probe", "#probe"],
    expected: ["true/1", "true/3", "true/5"]
  },
  {
    feature: "unstable_useId",
    id: "mui-stable-id",
    imports: ["useState", "useRef"],
    source: `function App(){const [n,set]=useState(0);const a=unstable_useId();const b=unstable_useId();const original=useRef(a);const custom=unstable_useId("field");return <button id="probe" onClick={()=>set(n+1)}>{[n,a!==b,a===original.current,a.length>0,custom].join("/")}</button>;}`,
    steps: ["#probe"],
    expected: ["0/true/true/true/field", "1/true/true/true/field"]
  },
  {
    feature: "unstable_useEnhancedEffect",
    id: "mui-effect-update",
    imports: ["useState"],
    source: `function App(){const [n,set]=useState(0);const [seen,record]=useState(-1);unstable_useEnhancedEffect(()=>{record(n);},[n]);return <button id="probe" onClick={()=>set(n+1)}>{n}/{seen}</button>;}`,
    steps: ["#probe"],
    expected: ["0/0", "1/1"]
  },
  {
    feature: "useForkRef",
    id: "mui-ref-fork",
    imports: ["useState", "useRef"],
    source: `function App(){const ref=useRef(null);const log=useRef("");const [out,set]=useState("start");const fork=useForkRef(ref,(v:any)=>{log.current+=String(v);return ()=>{log.current+="!";};});return <button id="probe" onClick={()=>{fork(3);fork(5);const a=ref.current;fork(null);set([a,ref.current===null,log.current].join("/"));}}>{out}</button>;}`,
    steps: ["#probe"],
    expected: ["start", "5/true/3!5!"]
  },
  expression(
    "createChainedFunction",
    `(() => {const state={log:""};const call=createChainedFunction((v:string)=>{state.log+="a"+v;},null,(v:string)=>{state.log+="b"+v;});call("!");return state.log;})()`
  )
];
hooks.push(
  {
    feature: "useFormControl",
    id: "mui-control-context",
    materialImports: ["FormControl"],
    child: `()=>{const c=useFormControl();return <button id="probe" onClick={()=>{c.onFilled();c.onFocus();}}>{[c.variant,c.color,c.size,c.required,c.error,c.focused,c.filled].join("/")}</button>}`,
    source: `function App(){return <FormControl variant="filled" size="small" required error><Row/></FormControl>}`,
    steps: ["#probe"],
    expected: [
      "filled/primary/small/true/true/false/false",
      "filled/primary/small/true/true/true/true"
    ]
  },
  {
    feature: "useRadioGroup",
    id: "mui-radio-context",
    materialImports: ["RadioGroup", "Radio"],
    child: `()=>{const g=useRadioGroup();return <span id="probe">{g.name}/{g.value}</span>}`,
    source: `function App(){return <RadioGroup name="speed" defaultValue="slow"><Radio value="slow"/><Radio value="fast"/><Row/></RadioGroup>}`,
    steps: ['input[value="fast"]'],
    expected: ["speed/slow", "speed/fast"]
  }
);
hooks.push({
  feature: "debounce",
  id: "mui-debounce-replace-clear",
  imports: ["useState"],
  source: `function App(){const [text,set]=useState("");return <button id="probe" onClick={()=>{const add=debounce((s:string,n:number)=>set((before:string)=>before+s+n),15);add("skip",1);add("keep",2);const cancel=debounce(()=>set("wrong"),5);cancel();cancel.clear();}}>{text||"start"}{text&&<span id="done"/>}</button>}`,
  steps: ["#probe"],
  ready: ["#probe", "#done"],
  expected: ["start", "keep2"]
});
hooks.push(
  {
    feature: "useMediaQuery",
    id: "mui-media-breakpoints",
    materialImports: ["createTheme", "ThemeProvider"],
    imports: ["useState"],
    child: `()=>{const [wide,set]=useState(false);const active=useMediaQuery((theme:any)=>theme.breakpoints.up(wide?"xl":"md"));const landscape=useMediaQuery("screen and (orientation: landscape) and (min-height: 30em)");const small=useMediaQuery("(max-width: 480px)");return <button id="probe" onClick={()=>set(!wide)}>{[active,landscape,small].join("/")}</button>}`,
    source: `function App(){return <ThemeProvider theme={createTheme()}><Row/></ThemeProvider>}`,
    steps: ["#probe"],
    expected: ["true/true/false", "false/true/false"]
  },
  {
    feature: "useScrollTrigger",
    id: "mui-scroll-threshold",
    imports: ["useState", "useEffect"],
    source: `function App(){const [target,set]=useState<any>(null);useEffect(()=>{const frame=requestAnimationFrame(()=>set(document.getElementById("scroller")));return ()=>cancelAnimationFrame(frame);},[]);const a=useScrollTrigger({target,threshold:40});const b=useScrollTrigger({target,threshold:40,disableHysteresis:true});return <div><div id="scroller" style={{height:50,overflow:"auto"}}><div style={{height:500}}>Content</div></div><button id="down" onClick={()=>target.scrollTop=150}>Down</button><button id="up" onClick={()=>target.scrollTop=80}>Up</button><span id="probe">{String(a)}/{String(b)}/{target?.scrollTop}</span>{target && <span id="mounted"/>}</div>}`,
    steps: ["#down", "#up"],
    ready: ["#mounted"],
    expected: ["false/false/0", "true/true/150", "false/true/80"]
  }
);
