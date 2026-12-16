# Covers: builtin.print
class Output:
    def __init__(self):
        self.events=[]
    def write(self,data):
        self.events.append(data)
    def flush(self):
        self.events.append(None)

out=Output()
print(print('x', 42, False, sep='|', end='α', flush=True,file=out))
print(end='',file=out)
print('final',file=out)
print(out.events)
for value in [42, False, b'x']:
    try:
        print('no',sep=value,file=out)
    except TypeError as e:
        print(str(e))
    try:
        print('no',end=value,file=out)
    except TypeError as e:
        print(str(e))
print(out.events)
