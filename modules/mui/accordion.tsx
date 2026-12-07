import type { Element } from "ziran";
import "./accordion.css";

interface AccordionProps {
  id:string; label:()=>string; expanded:()=>boolean; onChange:(expanded:boolean)=>void;
  disabled?:()=>boolean; children?:unknown;
}

// A controlled disclosure. Normal button behavior owns pointer and keyboard
// activation, and the app decides whether other sections should stay open.
export function Accordion(props:AccordionProps): Element {
  return <section id={props.id} className="mui-accordion">
    <h3 className="mui-accordion-heading">
      <button id={`${props.id}-summary`} type="button" className="mui-accordion-summary"
        aria-label={props.label()}
        aria-expanded={props.expanded()} aria-controls={`${props.id}-panel`}
        disabled={props.disabled?props.disabled():false}
        onClick={()=>{props.onChange(!props.expanded());}}>
        <span className="mui-accordion-label">{props.label()}</span>
        <span className="mui-accordion-indicator" aria-hidden={true}>{props.expanded()?"−":"+"}</span>
      </button>
    </h3>
    <div id={`${props.id}-panel`} className="mui-accordion-details" role="region"
      aria-labelledby={`${props.id}-summary`} when={props.expanded()}>{props.children}</div>
  </section>;
}
