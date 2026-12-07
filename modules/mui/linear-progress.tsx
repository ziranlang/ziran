import type { Element } from "ziran";
import { bufferedProgressValue,linearProgressFrame } from "./progress";
import { animationClock } from "../ui/animation";
import "./progress.css";

interface LinearProgressProps {
  id:string; label:()=>string; value?:()=>number;
  min?:number; max?:number; buffer?:()=>number; reverse?:boolean; valueText?:()=>string; className?:string;
}

export function LinearProgress(props:LinearProgressProps): Element {
  const clock=props.value?undefined:animationClock();
  const frame=()=>linearProgressFrame(clock?clock.elapsed():0,props.reverse)!;
  const value=()=>{
    const current=props.value?props.value():NaN;
    return bufferedProgressValue(current,props.buffer?props.buffer():current,props.min,props.max);
  };
  return <div id={props.id} className={`mui-linear-progress ${props.buffer?"mui-linear-progress-buffered":""} ${props.className??""}`}
    when={props.value?value()!==undefined:!props.buffer} onFrame={clock?clock.frame:undefined}
    role="progressbar" aria-label={props.label()} aria-valuemin={props.value?value()!.progress.min:undefined}
    aria-valuemax={props.value?value()!.progress.max:undefined} aria-valuenow={props.value?value()!.progress.value:undefined}
    aria-valuetext={props.valueText?props.valueText():props.value?`${value()!.progress.value}`:undefined}>
    <div when={!props.value} className="mui-linear-progress-remaining" aria-hidden={true} style={`flex-grow:${frame().before};`}/>
    <div className="mui-linear-progress-bar" aria-hidden={true} style={`flex-grow:${props.value?value()!.progress.percent:frame().bar};`}/>
    <div when={!!props.buffer} className="mui-linear-progress-buffer" aria-hidden={true}
      style={`flex-grow:${value()!.buffer.percent-value()!.progress.percent};`}/>
    <div className="mui-linear-progress-remaining" aria-hidden={true} style={`flex-grow:${props.value?100-value()!.buffer.percent:frame().after};`}/>
  </div>;
}
