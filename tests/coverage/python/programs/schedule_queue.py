# Covers: stdlib.sched.scheduler
# Reads: stdlib.sched.scheduler.queue
from sched import scheduler

clock = [10]


def advance(seconds):
    clock[0] += seconds


jobs = scheduler(lambda: clock[0], advance)
jobs.enter(3, 0, print, ('later',))
jobs.enter(1, 2, print, ('first tie',))
jobs.enter(1, 2, print, ('second tie',))
early = jobs.enterabs(11, 1, print, ('urgent',))
snapshot = jobs.queue
print([item.argument for item in snapshot])
snapshot.clear()
print(len(jobs.queue))
jobs.cancel(early)
print([item.argument for item in jobs.queue])
jobs.run()
print(clock, jobs.queue)
