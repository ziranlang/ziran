export interface Rectangle {x:number;y:number;width:number;height:number;}
export function spotlightFocus(anchor:Rectangle,width:number,height:number):Rectangle {
  const left=Math.max(0,anchor.x-8),top=Math.max(0,anchor.y-8);
  const right=Math.min(width,anchor.x+anchor.width+8),bottom=Math.min(height,anchor.y+anchor.height+8);
  return {x:left,y:top,width:Math.max(0,right-left),height:Math.max(0,bottom-top)};
}
export function spotlightPanel(focus:Rectangle,width:number,height:number,panelHeight:number):Rectangle {
  const w=Math.min(320,width-24),h=Math.min(height-24,panelHeight);
  let x=Math.max(12,Math.min(width-w-12,focus.x)),y=focus.y+focus.height+12;
  if(y+h>height-12) y=focus.y-h-12;
  if(y<12) {
    if(focus.x+focus.width+12+w<=width-12) {x=focus.x+focus.width+12;y=Math.min(focus.y,height-h-12);}
    else {x=Math.max(12,focus.x-w-12);y=Math.min(focus.y+focus.height+12,height-h-12);}
  }
  return {x,y:Math.max(12,y),width:w,height:h};
}
