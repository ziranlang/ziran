import { rgb } from "../color/rgb";

// Theme colors use unambiguous sRGB hex on every target.
export function normalizeColor(value:string): string {
  let text="";
  for(let i=0;i<value.length;i++) {
    const at="ABCDEF".indexOf(value[i]);
    text+=at<0?value[i]:"abcdef"[at];
  }
  if(text.length!==4 && text.length!==7) return "";
  if(text[0]!=="#") return "";
  for(let i=1;i<text.length;i++) if("0123456789abcdef".indexOf(text[i])<0) return "";
  return text.length===7?text:"#"+text[1]+text[1]+text[2]+text[2]+text[3]+text[3];
}
function channel(color:string,at:number): number {
  const digits="0123456789abcdef";
  return digits.indexOf(color[at])*16+digits.indexOf(color[at+1]);
}
export function mixColor(a:string,b:string,amount:number): string {
  const first=normalizeColor(a),second=normalizeColor(b);
  if(!first || !second || (amount-amount)!==0) return "";
  const n=Math.max(0,Math.min(1,amount));
  return rgb(Math.floor(channel(first,1)*(1-n)+channel(second,1)*n+0.5),
    Math.floor(channel(first,3)*(1-n)+channel(second,3)*n+0.5),
    Math.floor(channel(first,5)*(1-n)+channel(second,5)*n+0.5));
}
function linear(value:number): number {
  const n=value/255;
  return n<=0.04045?n/12.92:((n+0.055)/1.055)**2.4;
}
export function luminance(value:string): number {
  const color=normalizeColor(value);
  return color?0.2126*linear(channel(color,1))+0.7152*linear(channel(color,3))+0.0722*linear(channel(color,5)):NaN;
}
export function contrastRatio(a:string,b:string): number {
  const first=luminance(a),second=luminance(b);
  return (Math.max(first,second)+0.05)/(Math.min(first,second)+0.05);
}
export function contrastText(color:string): string {
  if(!normalizeColor(color)) return "";
  return contrastRatio(color,"#000000")>=contrastRatio(color,"#ffffff")?"#000000":"#ffffff";
}

export interface Palette {
  main:string; light:string; dark:string; contrast:string;
  container:string; onContainer:string; hover:string; pressed:string;
}
export function createPalette(value:string,dark=false): Palette | undefined {
  const main=normalizeColor(value);
  if(!main) return undefined;
  const contrast=contrastText(main),away=contrast==="#ffffff"?"#000000":"#ffffff";
  const container=mixColor(main,dark?"#121212":"#ffffff",dark?0.75:0.88);
  return {main,light:mixColor(main,"#ffffff",0.3),dark:mixColor(main,"#000000",0.3),contrast,
    container,onContainer:contrastText(container),hover:mixColor(main,away,0.12),pressed:mixColor(main,away,0.24)};
}
