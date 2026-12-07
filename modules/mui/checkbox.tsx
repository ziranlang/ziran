import type { Element } from "ziran";
import "./selection.css";

interface CheckboxProps {
  id:string; label:()=>string; checked?:()=>boolean; defaultChecked?:boolean;
  indeterminate?:()=>boolean; disabled?:()=>boolean; required?:boolean;
  onChange?:(checked:boolean)=>void; name?:string; value?:string; className?:string;
}

// Checkedness remains boolean even when the independent visual state is mixed.
// The shared input host owns labels, focus, keyboard activation and accessibility.
export function Checkbox(props:CheckboxProps): Element {
  return <label htmlFor={props.id} className={`mui-form-label ${props.disabled && props.disabled()?"mui-choice-disabled":""}`}>
    <input id={props.id} type="checkbox" name={props.name} value={props.value}
      className={props.className??""} aria-label={props.label()} required={!!props.required}
      checked={props.checked?props.checked():undefined} defaultChecked={!!props.defaultChecked}
      indeterminate={props.indeterminate?props.indeterminate():false}
      disabled={props.disabled?props.disabled():false}
      onChange={value=>{if(props.onChange) props.onChange(value);}}/>
    <span>{props.label()}</span>
  </label>;
}
