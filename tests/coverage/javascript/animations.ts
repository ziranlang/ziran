import type { Probes } from "../typescript/probes.ts";
import { browserProbes } from "./browser.ts";

export function animations(p: Probes) {
  const { run, group } = browserProbes(p);
  const element = `const el=document.createElement('div');document.body.appendChild(el);`;
  const effect =
    element +
    `const e=new window.KeyframeEffect(el,[{opacity:0},{opacity:1}],{duration:100,fill:'both'});`;
  // Seek synchronously so no observation depends on a frame being delivered.
  const animation = effect + `const a=new window.Animation(e,document.timeline);`;
  const bare = `const a=new window.Animation();`;
  run(
    "Animation",
    bare +
      `print(a instanceof window.EventTarget,a.effect,a.playState,a.timeline===document.timeline);`
  );
  group("Animation", bare, {
    addEventListener: `let n=0;a.addEventListener('finish',()=>{n++;},{once:true});a.dispatchEvent(new window.Event('finish'));a.dispatchEvent(new window.Event('finish'));print(n);`,
    removeEventListener: `let n=0;const count=()=>{n++;};a.addEventListener('cancel',count,true);a.removeEventListener('cancel',count,false);a.dispatchEvent(new window.Event('cancel'));print(n);a.removeEventListener('cancel',count,true);a.dispatchEvent(new window.Event('cancel'));print(n);`,
    prototype: `print(Object.getPrototypeOf(a)===window.Animation.prototype,window.Animation.prototype.constructor===window.Animation);`,
    id: `print(a.id.length);a.id='fade';print(a.id);`,
    timeline: `print(a.timeline===document.timeline);a.timeline=null;print(a.timeline);`,
    startTime: `print(a.startTime);a.startTime=42;print(a.startTime);a.startTime=null;print(a.startTime);`,
    playbackRate: `print(a.playbackRate);a.playbackRate=-2;print(a.playbackRate);a.playbackRate=0;print(a.playbackRate);`,
    updatePlaybackRate: `a.updatePlaybackRate(-3);print(a.playbackRate,a.playState);`
  });
  group("Animation", animation, {
    currentTime: `print(a.currentTime);a.currentTime=25;print(a.currentTime,e.getComputedTiming().progress);a.currentTime=-10;print(a.currentTime);`,
    effect: `const b=new window.Animation(e);print(a.effect,b.effect===e);b.effect=null;print(b.effect);`,
    playState: `print(a.playState);a.play();print(a.playState);a.pause();print(a.playState);a.finish();print(a.playState);a.cancel();print(a.playState);`,
    play: `a.play();print(a.currentTime,a.playState,el.getAnimations()[0]===a);`,
    pause: `a.currentTime=40;a.pause();print(a.currentTime,a.playState);`,
    pending: `print(a.pending);a.play();print(a.pending);a.cancel();print(a.pending);`,
    reverse: `a.reverse();print(a.currentTime,a.playState);`,
    finish: `a.finish();print(a.currentTime,a.playState);a.playbackRate=0;try{a.finish();}catch(err){print((err as Error).name);}`,
    cancel: `a.currentTime=30;a.cancel();print(a.currentTime,a.playState,el.getAnimations().length);`,
    commitStyles: `a.currentTime=25;a.commitStyles();a.cancel();print(el.style.opacity);`,
    replaceState: `print(a.replaceState);a.persist();print(a.replaceState);`,
    persist: `a.persist();a.cancel();print(a.replaceState);`,
    ready: `const first=a.ready;print(first===a.ready);a.play();print(first===a.ready);`,
    finished: `const first=a.finished;a.finish();print(first===a.finished);a.play();print(first===a.finished);`
  });
  for (const type of ["finish", "cancel", "remove"]) {
    const dispatch = `a.dispatchEvent(new window.AnimationPlaybackEvent('${type}',{currentTime:12}));`;
    const handler = `const listener=(ev:AnimationPlaybackEvent)=>print(ev.type,ev.currentTime,ev.target===a);`;
    run(
      "Animation.on" + type,
      bare + handler + `a.on${type}=listener;${dispatch}a.on${type}=null;${dispatch}`
    );
    run(
      "AnimationEventMap." + type,
      bare +
        `a.addEventListener('${type}',(ev:AnimationEventMap['${type}'])=>print(ev.type,ev.currentTime,ev.timelineTime));` +
        dispatch
    );
  }
  group("Animatable", element, {
    animate: `const a=el.animate({opacity:[0,1]},200);a.currentTime=50;print(a.effect!.getComputedTiming().progress);`,
    getAnimations: `const a=el.animate([],100);print(el.getAnimations()[0]===a);a.cancel();print(el.getAnimations().length);`
  });
  run(
    "GetAnimationsOptions.subtree",
    element +
      `const child=document.createElement('span');el.appendChild(child);child.animate([],100);print(el.getAnimations({subtree:false}).length,el.getAnimations({subtree:true}).length);`
  );
  for (const name of ["KeyframeEffect", "AnimationEffect"]) {
    run(
      name,
      effect +
        `print(e instanceof window.${name},Object.prototype.toString.call(e));try{Reflect.construct(window.${name},[]);}catch(err){print((err as Error).name);}`
    );
    run(
      name + ".prototype",
      effect +
        `print(window.${name}.prototype.isPrototypeOf(e),window.${name}.prototype.constructor===window.${name});`
    );
  }
  group("KeyframeEffect", effect, {
    target: `print(e.target===el);e.target=null;print(e.target);`,
    composite: `print(e.composite);e.composite='add';print(e.composite);`,
    pseudoElement: `print(e.pseudoElement);e.pseudoElement='::before';print(e.pseudoElement);`,
    getKeyframes: `const frames=e.getKeyframes();frames[0].opacity='1';print(frames[1].computedOffset,e.getKeyframes()[0].opacity);`,
    setKeyframes: `e.setKeyframes({opacity:[0,0.5,1]});print(e.getKeyframes()[1].computedOffset);e.setKeyframes(null);print(e.getKeyframes().length);`
  });
  group("AnimationEffect", animation, {
    getTiming: `const t=e.getTiming();t.duration=50;print(e.getTiming().duration,t.duration);`,
    updateTiming: `try{e.updateTiming({delay:10,duration:-1});}catch(err){print((err as Error).name);}print(e.getTiming().delay,e.getTiming().duration);`,
    getComputedTiming: `a.currentTime=20;const t=e.getComputedTiming();a.currentTime=80;print(t.progress,e.getComputedTiming().progress);`
  });
  for (const key of [
    "activeDuration",
    "currentIteration",
    "endTime",
    "localTime",
    "progress"
  ]) {
    run(
      "ComputedEffectTiming." + key,
      animation +
        `print(e.getComputedTiming().${key});e.updateTiming({delay:10,iterations:3,endDelay:5});a.currentTime=135;print(e.getComputedTiming().${key});`
    );
  }
  for (const [key, value] of Object.entries({
    delay: -25,
    direction: "'alternate'",
    duration: 240,
    easing: "'ease-in'",
    endDelay: 25,
    fill: "'backwards'",
    iterations: 2.5,
    iterationStart: 0.5
  })) {
    run(
      "EffectTiming." + key,
      element +
        `const opts:EffectTiming={${key}:${value}};const e=new window.KeyframeEffect(el,[],opts);print(e.getTiming().${key},e.getComputedTiming().${key});`
    );
    run(
      "OptionalEffectTiming." + key,
      effect +
        `const opts:OptionalEffectTiming={${key}:${value}};print(e.getTiming().${key});e.updateTiming(opts);print(e.getTiming().${key});`
    );
  }
  for (const [key, value] of Object.entries({
    offset: 0.25,
    easing: "'ease-out'",
    composite: "'add'"
  })) {
    run(
      "Keyframe." + key,
      element +
        `const frame:Keyframe={opacity:0,${key}:${value}};const e=new window.KeyframeEffect(el,[frame,{opacity:1}]);print(e.getKeyframes()[0].${key});`
    );
    run(
      "PropertyIndexedKeyframes." + key,
      element +
        `const frames:PropertyIndexedKeyframes={opacity:[0,1],${key}:[${value}]};const e=new window.KeyframeEffect(el,frames);for(const f of e.getKeyframes())print(f.${key});`
    );
  }
  for (const [key, value] of Object.entries({
    composite: "'accumulate'",
    pseudoElement: "'::after'"
  })) {
    run(
      "KeyframeEffectOptions." + key,
      element +
        `const e=new window.KeyframeEffect(el,[],{${key}:${value}});print(e.${key});`
    );
  }
  run(
    "KeyframeAnimationOptions.id",
    element +
      `const a=el.animate([],{id:'slide',duration:100});print(a.id,el.getAnimations()[0].id);`
  );
  run(
    "KeyframeAnimationOptions.timeline",
    element +
      `const t=new window.DocumentTimeline();const a=el.animate([],{timeline:t,duration:100});print(a.timeline===t,a.timeline===document.timeline);`
  );
  const timeline = `const t=new window.DocumentTimeline({originTime:100});`;
  for (const name of ["DocumentTimeline", "AnimationTimeline"]) {
    run(
      name,
      timeline +
        `print(t instanceof window.${name},t instanceof window.EventTarget,Object.prototype.toString.call(t));`
    );
    run(
      name + ".prototype",
      timeline +
        `print(window.${name}.prototype.isPrototypeOf(t),window.${name}.prototype.constructor===window.${name});`
    );
  }
  run(
    "DocumentTimelineOptions.originTime",
    timeline +
      `print(Math.round(Number(document.timeline.currentTime)-Number(t.currentTime)));`
  );
  run(
    "AnimationTimeline.currentTime",
    timeline +
      `print(typeof t.currentTime,t.currentTime===t.currentTime,Reflect.set(t,'currentTime',0));`
  );
}
