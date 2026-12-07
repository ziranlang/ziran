import type { Element } from "ziran";

interface SwitchProps {
  id:string; label:()=>string; checked:()=>boolean;
  disabled?:()=>boolean; onChange:(checked:boolean)=>void;
}

// Browser and native hosts share normal button keyboard/focus behavior.
export function Switch(props:SwitchProps): Element {
  return <button id={props.id} type="button" className="mui-switch" role="switch"
    aria-label={props.label()} aria-checked={props.checked()} disabled={props.disabled?props.disabled():false}
    onClick={()=>{props.onChange(!props.checked());}}>
    <div className="mui-switch-thumb"/>
  </button>;
}
