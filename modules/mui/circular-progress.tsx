import type { Element } from "ziran";
import { progressValue, circularProgressPath } from "./progress";
import "./progress.css";

interface CircularProgressProps {
  id:string; label:()=>string; value:()=>number;
  min?:number; max?:number; size?:number|(()=>number); thickness?:number|(()=>number);
  track?:boolean; valueText?:()=>string; className?:string;
}

export function CircularProgress(props:CircularProgressProps): Element {
  const size=()=>{const value=props.size;return typeof value==="function"?value():value??40;};
  const thickness=()=>{const value=props.thickness;return typeof value==="function"?value():value??3.6;};
  const value=()=>progressValue(props.value(),props.min,props.max);
  const path=()=>value()===undefined?undefined:circularProgressPath(value()!.percent,thickness());
  const valid=()=>size()===Math.floor(size()) && size()>0 && size()<=32767 && path()!==undefined;
  return <svg id={props.id} className={`mui-circular-progress ${props.className??""}`}
    when={valid()} width={size()} height={size()} viewBox="0 0 40 40" role="progressbar"
    aria-label={props.label()} aria-valuemin={value()!.min} aria-valuemax={value()!.max}
    aria-valuenow={value()!.value} aria-valuetext={props.valueText?props.valueText():`${value()!.value}`}>
    <circle when={!!props.track} cx={20} cy={20} r={(40-thickness())/2}
      fill="none" stroke="currentColor" stroke-opacity={0.2} stroke-width={thickness()} aria-hidden="true"/>
    <path d={path()!} fill="none" stroke="currentColor" stroke-width={thickness()} aria-hidden="true"/>
  </svg>;
}
