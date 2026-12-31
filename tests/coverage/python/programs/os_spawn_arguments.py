# Covers: stdlib.os
# Calls: stdlib.os.spawnv stdlib.os.posix_spawn
import os

for argv in ([], [''], 'true'):
    try:
        os.spawnv(os.P_WAIT, '/bin/true', argv)
    except (TypeError, ValueError) as error:
        print(str(error))

for args, env, actions in [([], {}, []), ([''], {}, []), (['true'], {'x=y': '1'}, []),
                           (['true'], {}, [(os.POSIX_SPAWN_CLOSE, -1)])]:
    try:
        os.posix_spawn('/dev/null/missing', args, env, file_actions=actions)
    except OSError as error:
        print(error.errno, error.filename)
    except ValueError as error:
        print(str(error))
