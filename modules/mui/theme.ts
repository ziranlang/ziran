import { createPalette } from "./colors";

export type PaletteName="primary"|"secondary"|"error"|"warning"|"info"|"success";
export type TypeVariant="h1"|"h2"|"h3"|"h4"|"h5"|"h6"|"subtitle1"|"subtitle2"|"body1"|"body2"|"button"|"caption"|"overline";
export interface TypographyOptions {size?:number;weight?:number;lineHeight?:number;letterSpacing?:number;}
export interface PaletteOptions {primary?:string;secondary?:string;error?:string;warning?:string;info?:string;success?:string;}
export interface TypographyVariants {
  h1?:TypographyOptions;h2?:TypographyOptions;h3?:TypographyOptions;h4?:TypographyOptions;h5?:TypographyOptions;h6?:TypographyOptions;
  subtitle1?:TypographyOptions;subtitle2?:TypographyOptions;body1?:TypographyOptions;body2?:TypographyOptions;
  button?:TypographyOptions;caption?:TypographyOptions;overline?:TypographyOptions;
}
export interface ThemeOptions {
  mode?:"light"|"dark";
  palette?:PaletteOptions;
  spacing?:number;
  radius?:number;
  density?:"compact"|"standard"|"comfortable";
  typography?:TypographyVariants;
}
export interface Theme {className:string;style:string;spacing:number;}
const palettes:PaletteName[]=["primary","secondary","error","warning","info","success"];
const variants:TypeVariant[]=["h1","h2","h3","h4","h5","h6","subtitle1","subtitle2","body1","body2","button","caption","overline"];
function token(name:string,value:string): string {return "--mui-"+name+":"+value+";";}
function finite(value:number,min:number,max:number): boolean {return (value-value)===0 && value>=min && value<=max;}

// Invalid options fail explicitly, before a partial theme reaches a renderer.
// A theme is plain data; creating it does not import the optional CSS or UI host.
export function createTheme(options:ThemeOptions={}): Theme | undefined {
  const dark=options.mode==="dark";
  let style="";
  for(let i=0;i<palettes.length;i++) {
    const name:PaletteName=palettes[i];
    const value=options.palette?options.palette[name]:undefined;
    if(value===undefined) continue;
    const p=createPalette(value,dark);
    if(!p) return undefined;
    style+=token(name+"-main",p.main)+token(name+"-light",p.light)+token(name+"-dark",p.dark)+token(name+"-contrast",p.contrast);
    style+=token(name+"-container",p.container)+token(name+"-on-container",p.onContainer)+token(name+"-hover",p.hover)+token(name+"-pressed",p.pressed);
  }
  const spacing=options.spacing??8;
  if(!finite(spacing,0,128)) return undefined;
  if(options.spacing!==undefined) for(let i=0;i<=12;i++) style+=token("space-"+i,(spacing*i)+"px");
  if(options.radius!==undefined) {
    const n=options.radius;
    if(!finite(n,0,63)) return undefined;
    style+=token("radius",n+"px")+token("radius-card",(n*3)+"px")+token("radius-dialog",(n*4)+"px");
  }
  for(let i=0;i<variants.length;i++) {
    const name:TypeVariant=variants[i];
    const type=options.typography?options.typography[name]:undefined;
    if(!type) continue;
    if(type.size!==undefined) {if(!finite(type.size,1,255)) return undefined;style+=token(name+"-size",type.size+"px");}
    if(type.weight!==undefined) {if(!finite(type.weight,100,900) || type.weight%10!==0) return undefined;style+=token(name+"-weight",String(type.weight));}
    if(type.lineHeight!==undefined) {if(!finite(type.lineHeight,0,20)) return undefined;style+=token(name+"-line-height",String(type.lineHeight));}
    if(type.letterSpacing!==undefined) {if(!finite(type.letterSpacing,-32,64)) return undefined;style+=token(name+"-letter-spacing",type.letterSpacing+"px");}
  }
  return {className:"mui "+(dark?"mui-dark":"mui-light")+(options.density==="compact"?" mui-compact":options.density==="comfortable"?" mui-comfortable":""),style,spacing};
}
export function spacing(theme:Theme,a:number,b?:number,c?:number,d?:number): string {
  const values=[a,b,c,d];let result="";
  for(let i=0;i<values.length;i++) {
    const value=values[i];if(value===undefined) break;
    if(!finite(value,-128,128)) return "";
    result+=(i?" ":"")+(value*theme.spacing)+"px";
  }
  return result;
}
