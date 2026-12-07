import { signal } from "ziran";
import type { Element } from "ziran";
import { focus } from "ziran/ui";
import type { KeyEvent } from "ziran/ui";

export interface TabItem {id:string; label:string; disabled?:boolean}
interface TabsProps {
  id:string; label:()=>string; items:()=>TabItem[]; value:()=>string;
  onChange:(value:string)=>void; orientation?:"horizontal"|"vertical";
  activation?:"automatic"|"manual";
}
interface TabPanelProps {tabs:string; value:string; selected:()=>string; children?:unknown}

// Only one enabled tab enters sequential focus. Moving focus and selecting a
// panel are separate actions when activation is manual.
export function Tabs(props:TabsProps): Element {
  const focused=signal("");
  const focusSelection=signal(props.value());
  function stop():string {
    const items=props.items();
    if(focusSelection.value!==props.value()) {
      focusSelection.value=props.value();
      focused.value="";
    }
    for(let i=0;i<items.length;i++) if(!items[i].disabled && items[i].id===focused.value) return items[i].id;
    for(let i=0;i<items.length;i++) if(!items[i].disabled && items[i].id===props.value()) return items[i].id;
    for(let i=0;i<items.length;i++) if(!items[i].disabled) return items[i].id;
    return "";
  }
  function select(id:string):void {
    focused.value=id;
    props.onChange(id);
  }
  function move(id:string,event:KeyEvent):boolean {
    if(event.ctrlKey || event.altKey) return false;
    const vertical=props.orientation==="vertical",key=event.key;
    const before=vertical?"ArrowUp":"ArrowLeft",after=vertical?"ArrowDown":"ArrowRight";
    if(key!==before && key!==after && key!=="Home" && key!=="End") return false;
    const items=props.items(),count=items.length;
    let current=-1;
    for(let i=0;i<count;i++) if(items[i].id===id) current=i;
    const backwards=key===before || key==="End";
    if(key==="Home") current=-1;
    if(key==="End") current=count;
    for(let n=1;n<=count;n++) {
      const item=items[(current+(backwards?-n:n)+count*2)%count];
      if(!item.disabled) {
        focused.value=item.id;
        if(props.activation!=="manual") props.onChange(item.id);
        focus(`${props.id}-tab-${item.id}`);
        return true;
      }
    }
    return true;
  }
  return <div id={props.id} className={`mui-tabs ${props.orientation==="vertical"?"mui-tabs-vertical":""}`}
    role="tablist" aria-label={props.label()} aria-orientation={props.orientation==="vertical"?"vertical":"horizontal"}>
    {props.items().map(item=><button id={`${props.id}-tab-${item.id}`} type="button" className="mui-tab"
      role="tab" aria-selected={props.value()===item.id} aria-controls={`${props.id}-panel-${item.id}`}
      tabIndex={!item.disabled && stop()===item.id?0:-1} disabled={item.disabled?true:false}
      onClick={()=>{select(item.id);}} onKeyDown={event=>move(item.id,event)}>{item.label}</button>)}
  </div>;
}

export function TabPanel(props:TabPanelProps): Element {
  return <section id={`${props.tabs}-panel-${props.value}`} className="mui-tab-panel" role="tabpanel"
    aria-labelledby={`${props.tabs}-tab-${props.value}`} tabIndex={0}
    when={props.selected()===props.value}>{props.children}</section>;
}
