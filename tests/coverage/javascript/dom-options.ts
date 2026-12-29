import type { browserProbes } from "./browser.ts";

const shadow = `const host=document.createElement('div');document.body.appendChild(host);const root=host.attachShadow({mode:'open'});const el=document.createElement('span');el.id='probe';el.textContent='shadow text';root.appendChild(el);const text=el.firstChild!;`;
const pop = `const source=document.createElement('button');const p=document.createElement('div');p.popover='auto';document.body.append(source,p);`;
const effect = `const target=document.createElement('div');document.body.appendChild(target);const frames=[{opacity:0},{opacity:1}];`;

export function domOptions({ run }: ReturnType<typeof browserProbes>) {
  run(
    "AssignedNodesOptions.flatten",
    shadow +
      `const outer=document.createElement('slot');const inner=document.createElement('slot');inner.name='inside';outer.appendChild(inner);inner.appendChild(el);root.appendChild(outer);print(outer.assignedNodes().length,outer.assignedNodes({flatten:true})[0]===el);`
  );
  run(
    "GetRootNodeOptions.composed",
    shadow +
      `print(text.getRootNode({composed:false})===root,text.getRootNode({composed:true})===document);`
  );
  run(
    "GetComposedRangesOptions.shadowRoots",
    shadow +
      `const s=window.getSelection()!;s.setBaseAndExtent(text,1,text,4);const a=s.getComposedRanges({shadowRoots:[root]})[0];const b=s.getComposedRanges({shadowRoots:[]})[0];print(a.startContainer===text,a.startOffset,a.endOffset,b.startContainer===document.body);`
  );
  run(
    "CaretPositionFromPointOptions.shadowRoots",
    shadow +
      `const r=el.getBoundingClientRect();const x=r.left+2,y=r.top+r.height/2;const a=document.caretPositionFromPoint(x,y,{shadowRoots:[root]});const b=document.caretPositionFromPoint(x,y,{shadowRoots:[]});print(a!.offsetNode===text,b!.offsetNode!==text);`
  );
  run(
    "NonElementParentNode.getElementById",
    shadow +
      `const scope:NonElementParentNode=root;print(scope.getElementById('probe')===el,document.getElementById('probe')===null);el.remove();print(scope.getElementById('probe')===null);`
  );
  run(
    "Node.baseURI",
    `const d=document.implementation.createHTMLDocument('base');const b=d.createElement('base');b.href='https://git.waozi.xyz/ziran/';d.head.appendChild(b);const n:Node=d.createTextNode('base');d.body.appendChild(n);print(n.baseURI);b.href='https://git.waozi.xyz/';print(n.baseURI);`
  );
  run(
    "LinkStyle.sheet",
    `const style=document.createElement('style');const link:LinkStyle=style;print(link.sheet===null);style.textContent='p {color:red}';document.head.appendChild(style);print(link.sheet instanceof window.CSSStyleSheet,link.sheet!.ownerNode===style);style.remove();print(link.sheet===null);`
  );
  run(
    "ShowPopoverOptions.source",
    pop +
      `let read=false;let linked=false;p.addEventListener('beforetoggle',e=>{linked=Reflect.get(e,'source')===source;});p.showPopover({get source(){read=true;return source;}});print(read,linked,p.matches(':popover-open'));p.hidePopover();`
  );
  run(
    "TogglePopoverOptions.force",
    pop +
      `print(p.togglePopover({force:true}),p.togglePopover({force:true}),p.matches(':popover-open'));print(p.togglePopover({force:false}),p.matches(':popover-open'));`
  );
  run(
    "ScrollOptions.behavior",
    `const box=document.createElement('div');box.style.cssText='width:30px;height:30px;overflow:auto';const item=document.createElement('div');item.style.height='300px';box.appendChild(item);document.body.appendChild(box);let read=false;box.scrollTo({top:80,get behavior(){read=true;return 'instant' as const;}});print(read,box.scrollTop);`
  );
  run(
    "FragmentDirective",
    `const f=document.fragmentDirective;print(f instanceof window.FragmentDirective,Object.prototype.toString.call(f));`
  );
  run(
    "FragmentDirective.prototype",
    `const f=document.fragmentDirective;print(Object.getPrototypeOf(f)===window.FragmentDirective.prototype,f.constructor===window.FragmentDirective);`
  );
  run(
    "DataTransfer.setDragImage",
    `const d=new window.DataTransfer();const el=document.createElement('div');d.setData('text/plain','drag');print(d.setDragImage(el,4,5),d.getData('text/plain'));try{Reflect.apply(d.setDragImage,d,[{},0,0]);}catch(e){print((e as Error).name);}`
  );
  run(
    "Animation.overallProgress",
    effect +
      `const a=target.animate(frames,{duration:1000,iterations:2});a.pause();a.currentTime=500;print(a.overallProgress);a.currentTime=1500;print(a.overallProgress);a.cancel();`
  );
  run(
    "AnimationTimeline.duration",
    `const t:AnimationTimeline=document.timeline;print('duration' in t,t.duration,Reflect.set(t,'duration',100));`
  );
  run(
    "PointerEventInit.coalescedEvents",
    `let read=false;const x=new window.PointerEvent('pointermove',{clientX:9});const e=new window.PointerEvent('pointermove',{get coalescedEvents(){read=true;return [x];}});print(read,e.type);`
  );
}
