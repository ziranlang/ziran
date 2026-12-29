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
