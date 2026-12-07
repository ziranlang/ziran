import type { Element } from "ziran";
import "./dialog.css";

interface DialogProps {
  id:string; open:()=>boolean; label:()=>string; width:()=>number;
  onCancel:()=>void; children?:unknown;
}

// The UI host owns the top layer, focus and dismissal. App state owns open.
export function Dialog(props:DialogProps): Element {
  return <dialog id={props.id} className="ziran-dialog" open={props.open()}
    width={props.width()} aria-label={props.label()} aria-modal={true} onCancel={props.onCancel}>
    {props.children}
  </dialog>;
}
