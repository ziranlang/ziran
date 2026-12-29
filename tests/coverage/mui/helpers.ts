import { expression } from "./classes.ts";

export const helpers = [
  ...["version", "major", "minor", "patch", "prerelease", "THEME_ID"].map((key) =>
    expression(key, `typeof ${key} + "/" + String(${key})`)
  ),
  ...["duration", "easing"].map((key) => expression(key, `JSON.stringify(${key})`)),
  expression(
    "getOffsetTop",
    `[getOffsetTop({height:31},"top"),getOffsetTop({height:31},"center"),getOffsetTop({height:31},"bottom"),getOffsetTop({height:31},-8)].join("/")`
  ),
  expression(
    "getOffsetLeft",
    `[getOffsetLeft({width:45},"left"),getOffsetLeft({width:45},"center"),getOffsetLeft({width:45},"right"),getOffsetLeft({width:45},7)].join("/")`
  ),
  expression(
    "getOverlayAlpha",
    `[getOverlayAlpha(0),getOverlayAlpha(0.5),getOverlayAlpha(1),getOverlayAlpha(24)].join("/")`
  ),
  expression(
    "areEqualValues",
    `[areEqualValues(2,"2"),areEqualValues(2,"02"),areEqualValues({id:2},{id:2}),areEqualValues(null,"null")].join("/")`
  ),
  expression(
    "isEmpty",
    `[isEmpty(null),isEmpty("  \\t"),isEmpty(" x "),isEmpty(0),isEmpty(false)].join("/")`
  ),
  expression(
    "unstable_getUnit",
    `[unstable_getUnit("-1.25rem"),unstable_getUnit("50 %"),unstable_getUnit(0),unstable_getUnit("12px")].join("/")`
  ),
  expression(
    "createStyles",
    `JSON.stringify(createStyles({root:{padding:8},label:{color:"tomato"}}))`
  ),
  expression(
    "unstable_composeClasses",
    `JSON.stringify(unstable_composeClasses({root:["root",false,"selected"],icon:["icon"],empty:[]},(key:string)=>"Test-"+key,{selected:"current",root:"custom"}))`
  )
];
helpers.push(
  expression(
    "isMuiElement",
    `[isMuiElement(<SvgIcon/>,["Icon","SvgIcon"]),isMuiElement(<OutlinedInput/>,["Input"]),isMuiElement(<Icon/>,["SvgIcon"]),isMuiElement(<span/>,["Icon"]),isMuiElement(null,["Input"])].join("/")`,
    "",
    ["SvgIcon", "OutlinedInput", "Icon"]
  ),
  {
    feature: "createSvgIcon",
    id: "mui-icon-factory",
    source: `function App(){const Mark=createSvgIcon(<path d="M0 0 L8 8"/>,"Mark");return <div id="probe"><Mark titleAccess="Tick" viewBox="0 0 16 16"/><Mark/></div>}`,
    read: (node) =>
      Array.from(node.querySelectorAll("svg"), (svg) =>
        [
          svg.getAttribute("role"),
          svg.getAttribute("viewBox"),
          svg.getAttribute("aria-hidden"),
          svg.querySelector("title")?.textContent,
          svg.querySelector("path")?.getAttribute("d")
        ].join("/")
      ).join("|"),
    expected: ["img/0 0 16 16//Tick/M0 0 L8 8|/0 0 24 24/true//M0 0 L8 8"]
  }
);
helpers.push(
  {
    feature: "ownerDocument",
    id: "mui-owner-document",
    imports: ["useState"],
    source: `function App(){const [result,set]=useState("start");return <button id="probe" onClick={(e:any)=>{const doc=ownerDocument(e.currentTarget);set([doc===ownerDocument(null),doc.getElementById("probe").id,typeof doc.querySelector].join("/"));}}>{result}</button>}`,
    steps: ["#probe"],
    expected: ["start", "true/probe/function"]
  },
  {
    feature: "ownerWindow",
    id: "mui-owner-window",
    imports: ["useState"],
    materialImports: ["ownerDocument"],
    source: `function App(){const [result,set]=useState("start");return <button id="probe" onClick={(e:any)=>{const win=ownerWindow(e.currentTarget);const same=win===ownerDocument(null).defaultView;win.setTimeout(()=>set([same,win===win.self,win===win.window].join("/")),5);}}>{result}{result!=="start"&&<span id="done"/>}</button>}`,
    steps: ["#probe"],
    ready: ["#probe", "#done"],
    expected: ["start", "true/true/true"]
  },
  {
    feature: "getActiveElement",
    id: "mui-active-element",
    imports: ["useState"],
    materialImports: ["ownerDocument"],
    source: `function App(){const [result,set]=useState("start");function read(e:any){set(getActiveElement(ownerDocument(e.currentTarget))?.id??"none");}return <div><button id="one" onClick={read}>First</button><button id="two" onClick={read}>Second</button><span id="probe">{result}</span></div>}`,
    steps: ["#one", "#two"],
    expected: ["start", "one", "two"]
  }
);
