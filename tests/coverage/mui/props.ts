import { expression } from "./classes.ts";

export const props = [
  expression(
    "createTransitions",
    `(() => {const t=createTransitions({duration:{standard:175},easing:{easeInOut:"linear"}});return [t.create(),t.create(["width","opacity"],{delay:2.5,duration:"1s"}),t.getAutoHeightDuration(0),t.getAutoHeightDuration(144),t.duration.short].join("/");})()`
  ),
  ...["makeStyles", "withStyles", "withTheme", "experimental_sx"].map((key) =>
    expression(
      key,
      `(() => {try { ${key}(); return "returned"; } catch(error:any) {return error.message;} })()`
    )
  ),
  expression(
    "capitalize",
    `[capitalize("hello World"),capitalize(""),capitalize("abc-xyz")].join("/")`
  ),
  expression(
    "setRef",
    `(() => {const ref={current:0};setRef(ref,4);const first=ref.current;setRef((n:number)=>{ref.current=n+1;},8);return [first,ref.current].join("/");})()`
  ),
  expression(
    "deprecatedPropType",
    `(() => {const state={calls:0};const validate=deprecatedPropType(()=>{state.calls++;return "error";},"removed");return [typeof validate,String(validate({old:1},"old","Test","prop","old")),state.calls].join("/");})()`
  ),
  expression(
    "requirePropFactory",
    `(() => {const requireKey=requirePropFactory("Example",{});const validate=requireKey("open");return [typeof requireKey,typeof validate,String(validate({label:"Test"},"label","Example","prop","label"))].join("/");})()`
  ),
  expression(
    "unsupportedProp",
    `[String(unsupportedProp({old:1},"old","Test","prop","old")),String(unsupportedProp({},"old","Test","prop","old"))].join("/")`
  ),
  expression(
    "private_excludeVariablesFromRoot",
    `JSON.stringify([private_excludeVariablesFromRoot("app"),private_excludeVariablesFromRoot("")])`
  ),
  expression(
    "shouldSkipGeneratingVar",
    `[shouldSkipGeneratingVar(["motion"]),shouldSkipGeneratingVar(["palette","primary"]),shouldSkipGeneratingVar(["palette","mode"]),shouldSkipGeneratingVar(["typography","h1"]),shouldSkipGeneratingVar(["custom_sxConfig"]),shouldSkipGeneratingVar(["spacing"])].join("/")`
  ),
  expression(
    "private_createMixins",
    `JSON.stringify(private_createMixins({up:(key:string)=>"size-"+key},{aside:{minWidth:200}}))`
  ),
  expression(
    "mergeSlotProps",
    `(() => {const log={order:""};const p=mergeSlotProps({className:"extra",style:{color:"blue"},sx:[{p:1}],onClick:()=>{log.order+="a";}},{className:"base",style:{padding:4,color:"red"},sx:{m:2},onClick:()=>{log.order+="b";}});p.onClick();return JSON.stringify([p.className,p.style,p.sx,log.order]);})()`
  )
];
