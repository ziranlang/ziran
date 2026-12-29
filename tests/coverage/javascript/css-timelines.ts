import type { browserProbes } from "./browser.ts";

const stage = `const root=document.createElement('div');root.style.cssText='width:120px;height:100px;overflow:scroll;position:relative';const subject=document.createElement('div');subject.style.cssText='height:40px;width:50px;margin-top:160px;margin-bottom:300px';root.appendChild(subject);document.body.appendChild(root);root.scrollTop=100;`;
const scroll = stage + `const t=new window.ScrollTimeline({source:root,axis:'y'});`;
const view =
  stage + `const t=new window.ViewTimeline({subject,axis:'block',inset:'10px 20px'});`;
const css = `const style=document.createElement('style');style.textContent='@keyframes fade{from{opacity:0}to{opacity:1}}';document.head.appendChild(style);const el=document.createElement('div');el.style.animation='fade 60s linear paused';document.body.appendChild(el);const a=el.getAnimations()[0] as CSSAnimation;`;
const reject = (expr: string) =>
  `try{${expr};print('accepted');}catch(e){print((e as Error).name);}`;

export function cssTimelines({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "CSSAnimation",
    css +
      `print(a instanceof window.CSSAnimation,a instanceof window.Animation,a.playState);a.cancel();print(el.getAnimations().length);`
  );
  group("CSSAnimation", css, {
    prototype: `print(Object.getPrototypeOf(a)===window.CSSAnimation.prototype,Object.getPrototypeOf(window.CSSAnimation.prototype)===window.Animation.prototype);`,
    animationName: `print(a.animationName,Reflect.set(a,'animationName','changed'),a.animationName);`
  });
  for (const action of ["add", "remove"]) {
    run(
      "CSSAnimation." + action + "EventListener",
      css +
        `let n=0;const f=()=>n++;a.addEventListener('finish',f);a.${action}EventListener('finish',f);a.dispatchEvent(new window.Event('finish'));print(n);a.removeEventListener('finish',f);`
    );
  }
  run(
    "Document.timeline",
    css +
      `print(document.timeline===a.timeline,document.timeline instanceof window.DocumentTimeline,Reflect.set(document,'timeline',null));`
  );
  const frames = `const effect=new window.KeyframeEffect(document.body,[{opacity:0,offset:0,easing:'ease-in',composite:'replace'},{opacity:0.2},{opacity:1,offset:1,composite:'add'}],100);const frames:ComputedKeyframe[]=effect.getKeyframes();`;
  for (const key of ["composite", "computedOffset", "offset", "easing"]) {
    run(
      "ComputedKeyframe." + key,
      frames + `print(frames.map(f=>String(f.${key})).join());`
    );
  }
  run(
    "ScrollTimeline",
    scroll +
      `print(t instanceof window.AnimationTimeline,Object.prototype.toString.call(t));` +
      reject(`Reflect.construct(window.ScrollTimeline,[{axis:'wrong'}])`)
  );
  group("ScrollTimeline", scroll, {
    prototype: `print(Object.getPrototypeOf(t)===window.ScrollTimeline.prototype,Object.getPrototypeOf(window.ScrollTimeline.prototype)===window.AnimationTimeline.prototype);`,
    axis: `print(t.axis,new window.ScrollTimeline({source:root}).axis,Reflect.set(t,'axis','x'));`,
    source: `print(t.source===root,new window.ScrollTimeline({source:null}).source===null,Reflect.set(t,'source',null));`
  });
  group("ScrollTimelineOptions", stage, {
    axis: `const o:ScrollTimelineOptions={axis:'inline',source:root};const t=new window.ScrollTimeline(o);o.axis='block';print(t.axis,new window.ScrollTimeline(o).axis);`,
    source: `const o:ScrollTimelineOptions={source:root};const t=new window.ScrollTimeline(o);o.source=null;print(t.source===root,new window.ScrollTimeline(o).source===null);`
  });
  run(
    "ViewTimeline",
    view +
      `print(t instanceof window.ScrollTimeline,t.source===root,Object.prototype.toString.call(t));`
  );
  group("ViewTimeline", view, {
    prototype: `print(Object.getPrototypeOf(t)===window.ViewTimeline.prototype,Object.getPrototypeOf(window.ViewTimeline.prototype)===window.ScrollTimeline.prototype);`,
    subject: `print(t.subject===subject,Reflect.set(t,'subject',root),t.subject===subject);`
  });
  for (const key of ["startOffset", "endOffset"]) {
    run(
      "ViewTimeline." + key,
      view +
        `await new Promise<void>(resolve=>window.requestAnimationFrame(()=>resolve()));const offset=t.${key}!;print(offset.toString(),Reflect.set(t,'${key}',null));`,
      true
    );
  }
  group("ViewTimelineOptions", stage, {
    axis: `const o:ViewTimelineOptions={subject,axis:'x'};const t=new window.ViewTimeline(o);o.axis='y';print(t.axis,new window.ViewTimeline(o).axis);`,
    subject: `const o:ViewTimelineOptions={subject};const t=new window.ViewTimeline(o);o.subject=root;print(t.subject===subject,new window.ViewTimeline(o).subject===root);`,
    inset:
      `const o:ViewTimelineOptions={subject,inset:'5px 10%'};print(new window.ViewTimeline(o).subject===subject);o.inset='invalid';` +
      reject("new window.ViewTimeline(o)")
  });
  for (const key of ["rangeStart", "rangeEnd"]) {
    run(
      "KeyframeAnimationOptions." + key,
      view +
        `const options:KeyframeAnimationOptions={timeline:t,${key}:'entry 25%'};const a=subject.animate([{opacity:0},{opacity:1}],options);const value=Reflect.get(a,'${key}') as TimelineRangeOffset;print(value.rangeName,value.offset!.toString());a.cancel();`
    );
  }
  for (const key of ["rangeName", "offset"]) {
    run(
      "TimelineRangeOffset." + key,
      view +
        `const range:TimelineRangeOffset={rangeName:'cover',offset:window.CSS.percent(35)};const a=subject.animate([{opacity:0},{opacity:1}],{timeline:t,rangeStart:range});const current=Reflect.get(a,'rangeStart') as TimelineRangeOffset;print(current.${key}!.toString(),current!==range);a.cancel();`
    );
  }
}
