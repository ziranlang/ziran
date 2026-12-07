import type { Element } from "ziran";
import "./selection.css";

export interface RadioOption {id:string;label:string;disabled?:boolean;}
interface RadioGroupProps {
  id:string; label:()=>string; items:()=>RadioOption[]; value:()=>string;
  onChange:(value:string)=>void; disabled?:()=>boolean; required?:boolean;
  row?:boolean; name?:string; className?:string;
}

// Real named radio inputs share the host's arrow navigation. Stable option IDs
// remain part of each control ID; the application owns a single selected value.
export function RadioGroup(props:RadioGroupProps): Element {
  const disabled=(item:RadioOption)=>!!item.disabled || !!(props.disabled && props.disabled());
  function tabStop():string {
    const items=props.items();let first="";
    for(let i=0;i<items.length;i++) if(!disabled(items[i])) {
      if(items[i].id===props.value()) return items[i].id;
      if(!first) first=items[i].id;
    }
    return first;
  }
  return <div id={props.id} role="radiogroup" aria-label={props.label()} aria-required={!!props.required}
    aria-orientation={props.row?"horizontal":"vertical"} className={`mui-radio-group ${props.row?"mui-radio-group-row":""} ${props.className??""}`}>
    {props.items().map(item=><label htmlFor={`${props.id}-${item.id}`}
      className={`mui-form-label ${disabled(item)?"mui-choice-disabled":""}`}>
      <input id={`${props.id}-${item.id}`} type="radio" name={props.name??props.id} value={item.id}
        aria-label={item.label} tabIndex={item.id===tabStop()?0:-1} checked={props.value()===item.id} disabled={disabled(item)} required={!!props.required}
        onChange={checked=>{if(checked) props.onChange(item.id);}}/>
      <span>{item.label}</span>
    </label>)}
  </div>;
}
