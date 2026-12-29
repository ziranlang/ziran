import { expression } from "./classes.ts";

export const themeTools = [
  expression(
    "unstable_createBreakpoints",
    `(() => {const b=unstable_createBreakpoints({values:{wide:100,small:0,mid:50},unit:"em",step:10});return JSON.stringify([b.keys,b.up("mid"),b.down("wide"),b.only("mid"),b.not("mid"),b.between("small","wide"),b.up("42rem")]);})()`
  ),
  expression(
    "private_createTypography",
    `(() => {const t=private_createTypography({},{fontSize:14,htmlFontSize:20,button:{color:"blue"},allVariants:{margin:0}});return JSON.stringify([t.pxToRem(25),t.h6,t.button,t.body2]);})()`
  ),
  expression(
    "adaptV4Theme",
    `(() => {const t=adaptV4Theme({palette:{type:"dark"},spacing:5,props:{MuiButton:{size:"small"}},overrides:{MuiButton:{root:{padding:4}}}});return JSON.stringify([t.palette.mode,t.palette.text.hint,t.spacing(1,2),t.mixins.gutters({color:"red"}),t.components]);})()`
  ),
  expression(
    "darkScrollbar",
    `JSON.stringify([darkScrollbar(),darkScrollbar({track:"black",thumb:"silver",active:"white"})])`
  )
];
themeTools.push(
  expression(
    "createTheme",
    `(() => {const t=createTheme({spacing:6,palette:{mode:"dark",primary:{main:"#336699"}},shape:{borderRadius:9}},{components:{MuiCard:{defaultProps:{square:true}}}});return JSON.stringify([t.palette.primary,t.palette.background.default,t.spacing(1,2),t.breakpoints.only("sm"),t.typography.h6.fontSize,t.shape.borderRadius,t.components.MuiCard.defaultProps.square]);})()`
  ),
  expression(
    "unstable_createMuiStrictModeTheme",
    `(() => {const t=unstable_createMuiStrictModeTheme({spacing:5,direction:"rtl"});return [t.unstable_strictMode,t.spacing(3),t.direction,t.palette.primary.main].join("/");})()`
  ),
  expression(
    "createColorScheme",
    `(() => {const d=createColorScheme({palette:{mode:"dark"},opacity:{switchTrack:0.7}});const l=createColorScheme({});return JSON.stringify([d.palette.primary.main,d.opacity,d.overlays.length,d.overlays[3],l.opacity,l.overlays]);})()`
  ),
  ...["extendTheme", "experimental_extendTheme"].map((key) =>
    expression(
      key,
      `(() => {const t=${key}({cssVarPrefix:"app",colorSchemes:{light:true,dark:{palette:{primary:{main:"#224466"}}}}});return [t.defaultColorScheme,t.getCssVar("palette-primary-main"),t.colorSchemes.dark.palette.primary.main,t.vars.palette.primary.main,t.spacing(2),t.vars.shape.borderRadius].join("/");})()`
    )
  )
);
themeTools.push(
  expression(
    "responsiveFontSizes",
    `(() => {const t=createTheme({typography:{h4:{fontSize:"36px"}}});const r=responsiveFontSizes(t);const s=responsiveFontSizes(t,{variants:["h4"],factor:3,disableAlign:true,breakpoints:["sm","xl"]});return JSON.stringify([r.typography.h4,r.typography.h6,r.typography.body1===t.typography.body1,s.typography.h4,t.typography.h4.fontSize]);})()`,
    "",
    ["createTheme"]
  )
);
themeTools.push(
  expression(
    "css",
    `(() => {const c=css({backgroundColor:"red",marginLeft:8,opacity:0.5,"--gap":2,"&:hover":{padding:0,color:"navy"}});return [c.name,c.styles,css("display:flex;").name].join("/");})()`
  ),
  expression(
    "keyframes",
    `(() => {const k=keyframes({from:{opacity:0},to:{opacity:1,transform:"scale(2)"}});return [k.name,k.styles,k.anim,k.toString()].join("/");})()`
  ),
  expression(
    "unstable_memoTheme",
    `(() => {let n=0;const f=unstable_memoTheme(({theme}:any)=>{n++;return {color:theme.color,padding:6,variants:[{props:{active:true},style:{opacity:0.5}}]}});const theme={color:"red"};const a=f({theme});const b=f({theme});const c=f({theme:{color:"black"}});return [n,a===b,b===c,a.style.styles,c.style.name,c.isProcessed,c.variants[0].style.styles].join("/");})()`
  )
);
themeTools.push(
  expression(
    "private_applyChildrenFocusVisible",
    `JSON.stringify([private_applyChildrenFocusVisible("0 0 0 2px #fafafa"),private_applyChildrenFocusVisible("var(--brand-ring)")])`
  ),
  expression(
    "enhanceHighContrast",
    `(() => {const base=createTheme({components:{MuiTooltip:{styleOverrides:{tooltip:{color:"red"}}}}});const t=enhanceHighContrast(base,{disabled:"ButtonText",buttonText:"Highlight"});const c=t.components;const track=c.MuiSlider.styleOverrides.track[1];return JSON.stringify([Object.keys(c),c.MuiTooltip.styleOverrides.tooltip,c.MuiAutocomplete.styleOverrides.listbox,track({ownerState:{disabled:true}}),track({ownerState:{disabled:false}}),base.components.MuiTooltip.styleOverrides.tooltip]);})()`,
    "",
    ["createTheme"]
  )
);
themeTools.push(
  expression(
    "unstable_enhanceDensity",
    `(() => {const theme=createTheme({spacing:6,components:{MuiCircularProgress:{defaultProps:{size:23}},MuiCheckbox:{styleOverrides:{root:{color:"red"}}}}});const d=unstable_enhanceDensity(theme,{touchTarget:40,spacing:{small:11}});const v=unstable_enhanceDensity(extendTheme({cssVarPrefix:"app"}));return JSON.stringify([d.spacing("small",2,"-xxSmall"),d.touchTarget,d.iconSize,d.components.MuiCircularProgress.defaultProps,d.components.MuiCheckbox.styleOverrides.root[0].width,d.components.MuiCheckbox.styleOverrides.root[1],d.mixins.toolbar.minHeight,theme.spacing(2),v.vars.iconSize,v.spacing("-medium"),unstable_enhanceDensity(d)===d]);})()`,
    "",
    ["createTheme", "extendTheme"]
  )
);
