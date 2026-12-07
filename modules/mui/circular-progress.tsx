import type { Element } from "ziran";
import { progressValue, circularProgressPath,circularProgressFrame } from "./progress";
import { animationClock } from "../ui/animation";
import "./progress.css";

interface CircularProgressProps {
  id:string; label:()=>string; value?:()=>number;
  min?:number; max?:number; size?:number|(()=>number); thickness?:number|(()=>number);
  track?:boolean; valueText?:()=>string; className?:string;
}

export function CircularProgress(props:CircularProgressProps): Element {
  const clock=props.value?undefined:animationClock();
  const size=()=>{const value=props.size;return typeof value==="function"?value():value??40;};
  const thickness=()=>{const value=props.thickness;return typeof value==="function"?value():value??3.6;};
  const value=()=>props.value?progressValue(props.value(),props.min,props.max):undefined;
  const frame=()=>circularProgressFrame(clock?clock.elapsed():0)!;
  const path=()=>props.value?(value()===undefined?undefined:circularProgressPath(value()!.percent,thickness())):
    circularProgressPath(frame().percent,thickness(),frame().rotation);
  const valid=()=>size()===Math.floor(size()) && size()>0 && size()<=32767 && path()!==undefined;
  return <svg id={props.id} className={`mui-circular-progress ${props.className??""}`}
    when={valid()} onFrame={clock?clock.frame:undefined} width={size()} height={size()} viewBox="0 0 40 40" role="progressbar"
    aria-label={props.label()} aria-valuemin={props.value?value()!.min:undefined} aria-valuemax={props.value?value()!.max:undefined}
    aria-valuenow={props.value?value()!.value:undefined} aria-valuetext={props.valueText?props.valueText():props.value?`${value()!.value}`:undefined}>
    <circle when={!!props.track} cx={20} cy={20} r={(40-thickness())/2}
      fill="none" stroke="currentColor" stroke-opacity={0.2} stroke-width={thickness()} aria-hidden="true"/>
    <path d={path()!} fill="none" stroke="currentColor" stroke-width={thickness()} aria-hidden="true"/>
  </svg>;
}
