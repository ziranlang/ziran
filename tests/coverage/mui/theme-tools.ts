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
