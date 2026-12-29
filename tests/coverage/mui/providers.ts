import type { Probe } from "../components/run.ts";

export const providers: Probe[] = [
  ...["ThemeProvider", "useTheme"].map((feature) => ({
    feature,
    id: `mui-provider-${feature}`,
    materialImports: [
      "createTheme",
      feature === "useTheme" ? "ThemeProvider" : "useTheme"
    ],
    child: `()=>{const theme=useTheme();return <span>{theme.spacing(2)}/{theme.direction}</span>}`,
    source: `function App(){const theme=createTheme({spacing:6,direction:"rtl"});return <div id="probe"><ThemeProvider theme={theme}><Row/>|<ThemeProvider theme={{direction:"ltr"}}><Row/></ThemeProvider></ThemeProvider>|<Row/></div>}`,
    expected: ["12px/rtl|12px/ltr|16px/ltr"]
  })),
  {
    feature: "useThemeProps",
    id: "mui-provider-defaults",
    materialImports: ["ThemeProvider", "createTheme"],
    child: `()=>{const p=useThemeProps({name:"MuiButton",props:{size:"small",disabled:false}});return <span>{p.size}/{String(p.disabled)}/{p.color}</span>}`,
    source: `function App(){const t=createTheme({components:{MuiButton:{defaultProps:{size:"large",disabled:true,color:"success"}}}});return <div id="probe"><ThemeProvider theme={t}><Row/></ThemeProvider></div>}`,
    expected: ["small/false/success"]
  },
  ...["CssVarsProvider", "Experimental_CssVarsProvider", "useColorScheme"].map(
    (feature) => {
      const tag = feature === "useColorScheme" ? "ThemeProvider" : feature;
      return {
        feature,
        id: `mui-provider-${feature}`,
        materialImports: [
          "extendTheme",
          "useTheme",
          feature === "useColorScheme" ? tag : "useColorScheme"
        ],
        child: `()=>{const state=useColorScheme();const theme=useTheme();return <button id="probe" onClick={()=>state.setMode(state.mode==="dark"?"light":"dark")}>{state.mode}/{state.colorScheme}/{theme.palette.mode}</button>}`,
        source: `function App(){const t=extendTheme({colorSchemeSelector:"class",colorSchemes:{light:true,dark:true}});return <${tag} theme={t} defaultMode="light" storageManager={null}><Row/></${tag}>}`,
        steps: ["#probe", "#probe"],
        expected: ["light/light/light", "dark/dark/light", "light/light/light"]
      };
    }
  )
];
providers.push({
  feature: "getInitColorSchemeScript",
  id: "mui-init-script-storage",
  source: `function App(){const script=getInitColorSchemeScript({attribute:".app-%s",defaultMode:"dark",defaultDarkColorScheme:"night",modeStorageKey:"probe-mode",colorSchemeStorageKey:"probe-theme"});return <span id="probe">{script.props.dangerouslySetInnerHTML.__html}</span>}`,
  read: (node) => {
    const doc = document.implementation.createHTMLDocument();
    const apply = new Function("document", node.textContent!);
    try {
      apply(doc);
      const dark = doc.documentElement.className;
      localStorage.setItem("probe-mode", "light");
      localStorage.setItem("probe-theme-light", "day");
      apply(doc);
      return [dark, doc.documentElement.className].join("/");
    } finally {
      localStorage.removeItem("probe-mode");
      localStorage.removeItem("probe-theme-light");
    }
  },
  expected: ["app-night/app-day"]
});
providers.push(
  {
    feature: "styled",
    id: "mui-styled-theme",
    imports: ["useState"],
    materialImports: ["createTheme", "ThemeProvider"],
    source: `const Chip=styled("button",{shouldForwardProp:(k:string)=>k!=="big"})(({theme,big}:any)=>({paddingLeft:theme.spacing(big?3:1),fontSize:big?20:14}));function App(){const [big,set]=useState(false);return <ThemeProvider theme={createTheme({spacing:5})}><Chip id="probe" big={big} onClick={()=>set(!big)}>Grow</Chip></ThemeProvider>}`,
    read: (node) => {
      const s = ((globalThis as any).ziranStyle ?? getComputedStyle)(node);
      return [node.tagName, s.paddingLeft, s.fontSize, node.hasAttribute("big")].join(
        "/"
      );
    },
    steps: ["#probe"],
    expected: ["BUTTON/5px/14px/false", "BUTTON/15px/20px/false"]
  },
  {
    feature: "StyledEngineProvider",
    id: "mui-styled-layer",
    materialImports: ["styled"],
    source: `const Label=styled("span")({paddingLeft:7});function App(){return <div id="probe"><Label>A</Label><StyledEngineProvider enableCssLayer><Label>B</Label></StyledEngineProvider><Label>C</Label></div>}`,
    read: (node) =>
      Array.from(node.querySelectorAll(":scope > span"), (c) =>
        [
          c.className.split("-")[0],
          ((globalThis as any).ziranStyle ?? getComputedStyle)(c).paddingLeft,
          c.textContent
        ].join("/")
      ).join("|"),
    expected: ["css/7px/A|mui/7px/B|css/7px/C"]
  }
);
