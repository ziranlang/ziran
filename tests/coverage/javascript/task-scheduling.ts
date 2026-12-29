import type { browserProbes } from "./browser.ts";

const controller = `const c=new window.TaskController({priority:'background'});const s=c.signal as TaskSignal;`;
const schedulerSetup = `const q=window.scheduler;`;
const error = (expr: string) =>
  `try{${expr};print('accepted');}catch(e){print(e instanceof Error?e.name:String(e));}`;

export function taskScheduling({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "scheduler",
    `print(window.scheduler===scheduler,await scheduler.postTask(()=>42));`,
    true
  );
  run(
    "WindowOrWorkerGlobalScope.scheduler",
    `const scope:WindowOrWorkerGlobalScope=window;print(scope.scheduler instanceof window.Scheduler,scope.scheduler===window.scheduler,Reflect.set(scope,'scheduler',null));`
  );
  run(
    "Scheduler",
    schedulerSetup +
      `print(q instanceof window.Scheduler,Object.prototype.toString.call(q));` +
      error("Reflect.construct(window.Scheduler,[])")
  );
  run(
    "Scheduler.prototype",
    schedulerSetup +
      `print(Object.getPrototypeOf(q)===window.Scheduler.prototype,q.constructor===window.Scheduler);`
  );
  const task = (name: string, body: string) => run(name, schedulerSetup + body, true);
  task(
    "Scheduler.postTask",
    `const seen:string[]=[];const pending=q.postTask(()=>{seen.push('task');return 7;});seen.push('sync');await Promise.resolve();seen.push('microtask');print(await pending,seen.join());` +
      error(`await q.postTask(()=>{throw new TypeError('bad');})`)
  );
  task(
    "Scheduler.yield",
    `const seen:string[]=[];const pending=q.yield().then(()=>seen.push('yield'));seen.push('sync');await Promise.resolve();seen.push('microtask');await pending;print(seen.join());`
  );
  task(
    "SchedulerPostTaskOptions.priority",
    `const opts:SchedulerPostTaskOptions={priority:'background'};print(await q.postTask(()=>5,opts));` +
      error(`await Reflect.apply(q.postTask,q,[()=>1,{priority:'invalid'}])`)
  );
  task(
    "SchedulerPostTaskOptions.delay",
    `const opts:SchedulerPostTaskOptions={delay:1};print(await q.postTask(()=>3,opts));opts.delay=-1;` +
      error("await q.postTask(()=>1,opts)")
  );
  task(
    "SchedulerPostTaskOptions.signal",
    `const a=new window.AbortController();const opts:SchedulerPostTaskOptions={signal:a.signal};let ran=false;const p=q.postTask(()=>{ran=true;},opts);a.abort('stop');` +
      error("await p") +
      `print(ran);`
  );
  run(
    "TaskController",
    controller +
      `print(c instanceof window.AbortController,s instanceof window.TaskSignal,s.aborted);c.abort('end');print(s.aborted,s.reason);`
  );
  group("TaskController", controller, {
    prototype: `print(Object.getPrototypeOf(c)===window.TaskController.prototype,Object.getPrototypeOf(window.TaskController.prototype)===window.AbortController.prototype);`,
    setPriority:
      `print(s.priority);c.setPriority('user-blocking');print(s.priority);` +
      error(`Reflect.apply(c.setPriority,c,['invalid'])`)
  });
  run(
    "TaskControllerInit.priority",
    `const o:TaskControllerInit={priority:'background'};const a=new window.TaskController(o);o.priority='user-visible';print((a.signal as TaskSignal).priority,(new window.TaskController(o).signal as TaskSignal).priority);`
  );
  run(
    "TaskSignal",
    controller +
      `print(s instanceof window.AbortSignal,s===c.signal,Object.prototype.toString.call(s));` +
      error("Reflect.construct(window.TaskSignal,[])")
  );
  group("TaskSignal", controller, {
    prototype: `print(Object.getPrototypeOf(s)===window.TaskSignal.prototype,Object.getPrototypeOf(window.TaskSignal.prototype)===window.AbortSignal.prototype);`,
    priority: `print((new window.TaskController().signal as TaskSignal).priority,s.priority,Reflect.set(s,'priority','user-visible'),s.priority);`,
    any: `const a=new window.AbortController();const joined=window.TaskSignal.any([a.signal,s]);print(joined.aborted);a.abort('first');c.abort('second');print(joined.aborted,joined.reason);`,
    onprioritychange: `let n=0;s.onprioritychange=()=>{n++;};c.setPriority('background');c.setPriority('user-visible');s.onprioritychange=null;c.setPriority('user-blocking');print(n,s.priority);`,
    addEventListener: `let n=0;const f=()=>n++;s.addEventListener('prioritychange',f);s.addEventListener('prioritychange',f);c.setPriority('user-visible');print(n);`,
    removeEventListener: `let n=0;const f=()=>n++;s.addEventListener('prioritychange',f);c.setPriority('user-visible');s.removeEventListener('prioritychange',f);c.setPriority('user-blocking');print(n);`
  });
  run(
    "TaskSignalEventMap.prioritychange",
    controller +
      `s.addEventListener('prioritychange',(e:TaskSignalEventMap['prioritychange'])=>print(e.type,e.target===s,s.priority));c.setPriority('user-blocking');`
  );
  run(
    "TaskSignalAnyInit.priority",
    controller +
      `const options:TaskSignalAnyInit={priority:s};const linked=window.TaskSignal.any([],options);print(linked.priority);c.setPriority('user-visible');print(linked.priority,linked.aborted);`
  );
  const idle = `const deadline=await new Promise<IdleDeadline>(resolve=>window.requestIdleCallback(resolve,{timeout:50}));`;
  run(
    "IdleDeadline",
    idle +
      `print(deadline instanceof window.IdleDeadline,typeof deadline.didTimeout,deadline.timeRemaining()>=0);`,
    true
  );
  run(
    "IdleDeadline.prototype",
    idle +
      `print(Object.getPrototypeOf(deadline)===window.IdleDeadline.prototype,deadline.constructor===window.IdleDeadline);`,
    true
  );
  run(
    "IdleRequestOptions.timeout",
    `let reads=0;const options:IdleRequestOptions={get timeout(){reads++;return 50;}};const deadline=await new Promise<IdleDeadline>(resolve=>window.requestIdleCallback(resolve,options));print(reads,typeof deadline.didTimeout);`,
    true
  );
}
