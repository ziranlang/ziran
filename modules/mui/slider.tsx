import type { Element } from "ziran";

interface SliderProps {
  id:string; label:()=>string; value:()=>string|number; onChange:(value:string)=>void;
  onCommit?:(value:string)=>void; disabled?:()=>boolean;
  min?:number; max?:number; step?:number|"any"; name?:string; className?:string;
  valueText?:()=>string;
}

// Native and browser hosts own range constraints, pointer capture and keys.
export function Slider(props:SliderProps): Element {
  return <input id={props.id} type="range" name={props.name}
    className={`mui-slider ${props.className?props.className:""}`}
    min={props.min===undefined?0:props.min} max={props.max===undefined?100:props.max}
    step={props.step===undefined?1:props.step} value={props.value()}
    aria-label={props.label()} aria-valuetext={props.valueText?props.valueText():undefined}
    disabled={props.disabled?props.disabled():false}
    onInput={(value:string)=>{props.onChange(value);}}
    onChange={(value:string)=>{if(props.onCommit) props.onCommit(value);}}/>;
}
