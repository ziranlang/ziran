import type { Element } from "ziran";
import { progressValue } from "./progress";
import "./progress.css";

interface LinearProgressProps {
  id:string; label:()=>string; value:()=>number;
  min?:number; max?:number; valueText?:()=>string; className?:string;
}

export function LinearProgress(props:LinearProgressProps): Element {
  const value=()=>progressValue(props.value(),props.min,props.max);
  return <div id={props.id} className={`mui-linear-progress ${props.className?props.className:""}`}
    when={value()!==undefined} role="progressbar" aria-label={props.label()} aria-valuemin={value()!.min}
    aria-valuemax={value()!.max} aria-valuenow={value()!.value} aria-valuetext={props.valueText?props.valueText():`${value()!.value}`}>
    <div className="mui-linear-progress-bar" aria-hidden={true} style={`flex-grow:${value()!.percent};`}/>
    <div className="mui-linear-progress-remaining" aria-hidden={true} style={`flex-grow:${100-value()!.percent};`}/>
  </div>;
}
