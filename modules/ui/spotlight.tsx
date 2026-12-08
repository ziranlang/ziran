import {bounds,viewport} from "ziran/ui";
import type {Element} from "ziran";
import type {KeyEvent} from "ziran/ui";
import {spotlightFocus,spotlightPanel} from "./spotlight-layout";
import {fitText} from "./text-fit";
import {scrollBy} from "../scroll";
import "./spotlight.css";

interface SpotlightProps {
  id:string;open:()=>boolean;anchor:()=>string;label:()=>string;text:()=>string;
  progress:()=>string;previousLabel:()=>string;nextLabel:()=>string;closeLabel:()=>string;
  hasPrevious:()=>boolean;onPrevious:()=>void;onNext:()=>void;onClose:()=>void;
  previousIcon?:Element;nextIcon?:Element;closeIcon?:Element;
}
export function Spotlight(props:SpotlightProps):Element {
  let attemptedReveal="";
  const view=()=>viewport();
  const panelWidth=()=>Math.min(320,view().width-24);
  const paragraph=fitText(props.id+"-text",props.text,()=>panelWidth()-32,()=>view().height-152,13,12);
  const target=()=>bounds(props.anchor());
  const focus=()=>spotlightFocus(target()??{x:0,y:0,width:0,height:0},view().width,view().height);
  const visible=()=>props.open() && view().width>=200 && view().height>=156 && !!target() && focus().width>0 && focus().height>0;
  function revealDelta():number {
    const box=target();if(!box) return 0;
    if(box.y<16 || box.height>view().height-32) return Math.floor(box.y-16);
    return box.y+box.height>view().height-16?Math.ceil(box.y+box.height-view().height+16):0;
  }
  function revealKey():string {
    const box=target();return `${props.anchor()}:${view().width}:${view().height}:${box?box.y:0}:${box?box.height:0}`;
  }
  function needsReveal():boolean {
    if(!props.open()) {attemptedReveal="";return false;}
    return revealDelta()!==0 && attemptedReveal!==revealKey();
  }
  function reveal():boolean {attemptedReveal=revealKey();scrollBy(revealDelta());return true;}
  function panel() {
    return spotlightPanel(focus(),view().width,view().height,paragraph.layout().height+128);
  }
  function keys(event:KeyEvent):boolean {
    if(event.ctrlKey || event.altKey) return false;
    if(event.key==="Escape") props.onClose();
    else if(event.key==="ArrowLeft") props.onPrevious();
    else if(event.key==="ArrowRight" || event.key==="Enter") props.onNext();
    else return false;
    return true;
  }
  return <div>
    <div when={needsReveal()} onFrame={reveal}/>
    <dialog id={props.id} className="ziran-spotlight" open={visible()} aria-label={props.label()} aria-describedby={`${props.id}-text`}
    width={view().width} height={view().height} style={`max-height:${view().height}px`} onCancel={props.onClose}>
    <svg width={view().width} height={view().height} aria-hidden={true}>
      <g fill="#000000" fill-opacity={.6}>
        <rect x={0} y={0} width={view().width} height={focus().y}/>
        <rect x={0} y={focus().y} width={focus().x} height={focus().height}/>
        <rect x={focus().x+focus().width} y={focus().y} width={Math.max(0,view().width-focus().x-focus().width)} height={focus().height}/>
        <rect x={0} y={focus().y+focus().height} width={view().width} height={Math.max(0,view().height-focus().y-focus().height)}/>
      </g>
      <rect id={`${props.id}-focus`} x={focus().x} y={focus().y} width={focus().width} height={focus().height} rx={8} fill="none" stroke="#0b0b0b" stroke-width={1}/>
    </svg>
    <section id={`${props.id}-panel`} className="ziran-spotlight-panel" width={panel().width}
      style={`margin-left:${panel().x}px;margin-top:${panel().y-view().height}px`} onClick={()=>{props.onNext();return true;}}>
      <header className="ziran-spotlight-header">
        <p aria-live="polite">{props.progress()}</p><div className="ziran-spotlight-space"/>
        <button id={`${props.id}-close`} className="ziran-spotlight-close" aria-label={props.closeLabel()}
          onClick={()=>{props.onClose();return true;}} onKeyDown={keys}>{props.closeIcon??"×"}</button>
      </header>
      {paragraph.measurements}
      <p id={`${props.id}-text`} className="ziran-fitted-text ziran-spotlight-text"
        style={`font-size:${paragraph.layout().size}px;height:${paragraph.layout().height}px;max-height:${paragraph.layout().height}px`}>{props.text()}</p>
      <footer className="ziran-spotlight-actions">
        <button id={`${props.id}-previous`} width={(panelWidth()-44)/2} when={props.hasPrevious()} onClick={()=>{props.onPrevious();return true;}} onKeyDown={keys}>
          {props.previousIcon}<span>{props.previousLabel()}</span></button>
        <div when={!props.hasPrevious()} width={(panelWidth()-44)/2}/>
        <button id={`${props.id}-next`} width={(panelWidth()-44)/2} className="ziran-spotlight-next" autoFocus={true} onClick={()=>{props.onNext();return true;}} onKeyDown={keys}>
          <span>{props.nextLabel()}</span>{props.nextIcon}</button>
      </footer>
    </section>
    </dialog>
  </div>;
}
