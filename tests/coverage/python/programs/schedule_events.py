# Covers: stdlib.sched
# Calls: stdlib.sched.scheduler stdlib.sched.scheduler.cancel stdlib.sched.scheduler.empty stdlib.sched.scheduler.enter stdlib.sched.scheduler.enterabs stdlib.sched.scheduler.run
from sched import scheduler, Event

clock=[2]
log=[]
def now():
    return clock[0]
def sleep(dt):
    log.append(('delay',dt))
    clock[0]+=dt
def step(name, count=1):
    log.append((name,count,now()))
    if name=='a':
        s.enter(0,1,step,('added',))
s=scheduler(timefunc=now,delayfunc=sleep)
print(s.empty(),s.run(blocking=False))
a=s.enter(4,1,step,argument=('a',),kwargs={'count':7})
b=s.enterabs(6,1,step,('b',))
c=s.enterabs(6,0,step,('first',))
x=s.enter(1,1,step,('unused',))
print(a.time,a.priority,a.sequence,a.action is step,a.argument,a.kwargs,a[:3],isinstance(a,Event))
print([e.sequence for e in s.queue],s.cancel(x),s.empty())
copy=s.queue
copy.clear()
print([e.sequence for e in s.queue],s.run(False),log)
print(s.run(),s.empty(),log)
