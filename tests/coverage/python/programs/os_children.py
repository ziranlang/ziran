# Covers: stdlib.os.posix_spawn stdlib.os.posix_spawnp stdlib.os.wait stdlib.os.waitpid stdlib.os.pidfd_open
import os

pid = os.posix_spawn('/bin/false', ['false'], {})
try:
    fd = os.pidfd_open(pid=pid)
    os.close(fd)
finally:
    child, status = os.waitpid(pid, 0)
print(child == pid, os.waitstatus_to_exitcode(status))

pid = os.posix_spawnp('true', (b'true',), {}, setsigmask=(), resetids=True)
child, status = os.wait()
print(child == pid, status)

r, w = os.pipe()
actions = [(os.POSIX_SPAWN_DUP2, w, 1), (os.POSIX_SPAWN_CLOSE, w),
           (os.POSIX_SPAWN_OPEN, 0, '/dev/null', os.O_RDONLY, 0)]
pid = os.posix_spawn(b'/usr/bin/env', ['env'], {'WORD': 'hello world'}, file_actions=actions)
os.close(w)
child, status = os.waitpid(pid, 0)
print(child == pid, status, os.read(r, 64))
os.close(r)
try:
    os.waitpid(pid, os.WNOHANG)
except ChildProcessError as error:
    print(error.errno)

for args, env, actions in [([], {}, []), ([''], {}, []), (['true'], {'x=y': '1'}, []),
                           (['true'], {}, [(os.POSIX_SPAWN_CLOSE, -1)]), (['true'], {}, [])]:
    try:
        os.posix_spawn('/dev/null/missing', args, env, file_actions=actions)
    except OSError as error:
        print(error.errno, error.filename)
    except ValueError as error:
        print(str(error))
