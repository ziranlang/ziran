import type { Element } from "ziran";
import { bufferedProgressValue } from "./progress";
import "./progress.css";

interface LinearProgressProps {
  id:string; label:()=>string; value:()=>number;
  min?:number; max?:number; buffer?:()=>number; valueText?:()=>string; className?:string;
}

export function LinearProgress(props:LinearProgressProps): Element {
  const value=()=>{
    const current=props.value();
    return bufferedProgressValue(current,props.buffer?props.buffer():current,props.min,props.max);
  };
  return <div id={props.id} className={`mui-linear-progress ${props.buffer?"mui-linear-progress-buffered":""} ${props.className??""}`}
    when={value()!==undefined} role="progressbar" aria-label={props.label()} aria-valuemin={value()!.progress.min}
    aria-valuemax={value()!.progress.max} aria-valuenow={value()!.progress.value} aria-valuetext={props.valueText?props.valueText():`${value()!.progress.value}`}>
    <div className="mui-linear-progress-bar" aria-hidden={true} style={`flex-grow:${value()!.progress.percent};`}/>
    <div when={!!props.buffer} className="mui-linear-progress-buffer" aria-hidden={true}
      style={`flex-grow:${value()!.buffer.percent-value()!.progress.percent};`}/>
    <div className="mui-linear-progress-remaining" aria-hidden={true} style={`flex-grow:${100-value()!.buffer.percent};`}/>
  </div>;
}
