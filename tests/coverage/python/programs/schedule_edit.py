# Covers: stdlib.sched
from sched import scheduler

log=[]
clock=[0]
def delay(dt):
    if dt>0:
        clock[0]+=dt
        if clock[0]==1:
            job.cancel(event)
            job.enterabs(1,2,action,('new',))
def action(v):
    log.append(v)
job=scheduler(lambda:clock[0],delay)
event=job.enterabs(1,2,action,('old',))
job.enterabs(4,1,action,('other',))
job.run()
print(log,clock,job.queue)
