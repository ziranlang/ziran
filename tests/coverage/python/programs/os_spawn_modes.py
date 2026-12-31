# Covers: stdlib.os.spawnv stdlib.os.spawnve stdlib.os.spawnvp stdlib.os.spawnvpe stdlib.os.spawnl stdlib.os.spawnle stdlib.os.spawnlp stdlib.os.spawnlpe
import os

print(os.spawnv(os.P_WAIT, '/bin/false', ['false']))
print(os.spawnve(mode=os.P_WAIT, file=b'/bin/true', args=(b'true',), env={}))
print(os.spawnvp(os.P_WAIT, 'true', ['true']))
print(os.spawnvpe(os.P_WAIT, 'true', ['true'], {'PATH': '/dev/null'}))
print(os.spawnl(os.P_WAIT, '/bin/true', 'true'))
print(os.spawnle(os.P_WAIT, '/bin/false', 'false', {}))
print(os.spawnlp(os.P_WAIT, 'false', 'false'))
pid = os.spawnlpe(os.P_NOWAIT, 'true', 'true', {b'PATH': b'/bin'})
print(pid > 0, os.waitpid(pid, 0) == (pid, 0))
for argv in ([], [''], 'true'):
    try:
        os.spawnv(os.P_WAIT, '/bin/true', argv)
    except (TypeError, ValueError) as error:
        print(str(error))
print(os.spawnvpe(os.P_WAIT, 'true', ['true'], {'PATH': '/dev/null:/bin'}))
print(os.spawnvpe(os.P_WAIT, '/bin/true', ['true'], {'PATH': '/dev/null'}))
