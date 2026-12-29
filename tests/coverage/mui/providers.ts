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
