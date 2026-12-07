import { signal } from "ziran";
import type { Element } from "ziran";
import { focus } from "ziran/ui";
import type { KeyEvent } from "ziran/ui";
import { Popover } from "../ui/popover";
import { equalIgnoringCase } from "../text/ascii";
import type { PopoverPlacement } from "../ui/popover";

export interface MenuItem {
  id:string; label:string; disabled?:boolean;
  kind?:"action"|"checkbox"|"radio"|"separator"; checked?:boolean;
}
interface MenuProps {
  id:string; label:()=>string; items:()=>MenuItem[]; open:()=>boolean;
  onOpenChange:(open:boolean)=>void; onSelect:(id:string)=>void;
  disabled?:()=>boolean; placement?:PopoverPlacement; width?:number;
  className?:string; triggerClassName?:string;
}
export function Menu(props:MenuProps): Element {
  const prefix=signal(""),lastTyped=signal(0);
  function hasItems():boolean {
    const items=props.items();
    for(let i=0;i<items.length;i++) if(items[i].kind!=="separator") return true;
    return false;
  }
  function itemId(id:string):string {return `${props.id}-item-${id}`;}
  function close():void {props.onOpenChange(false);prefix.value="";}
  function show(last:boolean):void {
    if(props.disabled && props.disabled()) return;
    const items=props.items();props.onOpenChange(true);prefix.value="";
    for(let n=0;n<items.length;n++) {
      const item=items[last?items.length-1-n:n];
      if(item.kind!=="separator") {focus(itemId(item.id));return;}
    }
    focus(`${props.id}-list`);
  }
  function choose(item:MenuItem):void {
    if(item.disabled || item.kind==="separator") return;
    props.onSelect(item.id);close();
  }
  function move(id:string,event:KeyEvent):boolean {
    if(event.ctrlKey || event.altKey) return false;
    const key=event.key,items=props.items(),count=items.length;
    if(key==="Tab") {close();return false;}
    let current=-1;
    for(let i=0;i<count;i++) if(items[i].id===id) current=i;
    const arrows=key==="ArrowUp" || key==="ArrowDown" || key==="Home" || key==="End";
    if(arrows) {
      prefix.value="";
      const backwards=key==="ArrowUp" || key==="End";
      if(key==="Home") current=-1;
      if(key==="End") current=count;
      for(let n=1;n<=count;n++) {
        const item=items[(current+(backwards?-n:n)+count*2)%count];
        if(item.kind!=="separator") {focus(itemId(item.id));return true;}
      }
      return true;
    }
    if(key==="Enter" || key===" ") {
      if(current>=0) choose(items[current]);
      return true;
    }
    if(key.length===1) {
      const now=Date.now(),letter=key;
      let search=now-lastTyped.value>=0 && now-lastTyped.value<500?prefix.value+letter:letter;
      // Repeated letters cycle through matching items.
      let repeated=true;
      for(let i=0;i<search.length;i++) if(!equalIgnoringCase(search.charAt(i),letter)) repeated=false;
      if(repeated) search=letter;
      const start=search.length>1?0:1;
      for(let attempt=0;attempt<2;attempt++) {
        for(let n=start;n<count+start;n++) {
          const item=items[(current+n+count)%count];
          if(item.kind!=="separator" && equalIgnoringCase(item.label.slice(0,search.length),search)) {
            prefix.value=search;lastTyped.value=now;focus(itemId(item.id));return true;
          }
        }
        search=letter;
      }
      prefix.value=letter;lastTyped.value=now;return true;
    }
    return false;
  }
  return <div className={`mui-menu-control ${props.className??""}`}>
    <button id={`${props.id}-trigger`} type="button" className={props.triggerClassName??""} aria-haspopup="menu"
      aria-expanded={props.open()} aria-controls={`${props.id}-list`}
      disabled={props.disabled?props.disabled():false}
      onClick={()=>{if(props.open()) close();else show(false);}}
      onKeyDown={event=>{
        if(event.key!=="ArrowDown" && event.key!=="ArrowUp") return false;
        show(event.key==="ArrowUp");return true;
      }}>{props.label()}</button>
    <Popover id={props.id} anchor={`${props.id}-trigger`} open={props.open} onClose={close}
      width={props.width} placement={props.placement} className="mui-menu">
      <div id={`${props.id}-list`} role="menu" aria-labelledby={`${props.id}-trigger`} tabIndex={-1}
        onKeyDown={event=>hasItems()?false:move("",event)}>
        {props.items().map(item=><div>
          <div when={item.kind==="separator"} role="separator" className="mui-divider"/>
          <button when={item.kind!=="separator"} id={itemId(item.id)} type="button" className="mui-menu-item"
            role={item.kind==="checkbox"?"menuitemcheckbox":item.kind==="radio"?"menuitemradio":"menuitem"}
            aria-disabled={item.disabled?true:false}
            aria-checked={item.kind==="checkbox" || item.kind==="radio"?!!item.checked:undefined}
            tabIndex={-1} onClick={()=>{choose(item);}} onKeyDown={event=>move(item.id,event)}>
            <span className="mui-menu-check" aria-hidden="true">{item.checked?"✓":""}</span>
            <span>{item.label}</span>
          </button>
        </div>)}
      </div>
    </Popover>
  </div>;
}
