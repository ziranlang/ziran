# Covers: stdlib.sched
import sched

events=[]
clock=[0]
def delay(x):
    clock[0]+=x
    events.append(('delay',x))
def fail():
    raise ValueError('action failed')
s=sched.scheduler(lambda: clock[0], delay)
a=s.enterabs(-2,1,fail)
b=s.enterabs(0,1,events.append,('called',))
c=s.enterabs(1,1,events.append,('last',))
try:
    s.run()
except ValueError as e:
    print(str(e),events,[item.time for item in s.queue])
try:
    s.cancel(a)
except ValueError as e:
    print(str(e))
print(s.run(blocking=False),events,s.empty())
print(s.run(),events,s.empty())
